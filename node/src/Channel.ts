import * as os from 'node:os';
import type { Duplex } from 'node:stream';
import { info, warn } from 'node:console';
import * as flatbuffers from 'flatbuffers';
import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import { WorkerClosedError, NotFoundError } from './errors';
import { ChannelRequest } from './fbs/channel/channel-request';
import { ChannelRequestBody } from './fbs/channel/channel-request-body';
import { ChannelRequestResponse } from './fbs/channel/channel-request-response';
import { ChannelRequestErrorType } from './fbs/channel/channel-request-error-type';
import { ChannelNotification } from './fbs/channel/channel-notification';
import { ChannelNotificationBody } from './fbs/channel/channel-notification-body';
import { ChannelSocketMessage } from './fbs/channel/channel-socket-message';
import { ChannelSocketMessageBody } from './fbs/channel/channel-socket-message-body';
import { ChannelSocketLog } from './fbs/channel/channel-socket-log';

const IS_LITTLE_ENDIAN = os.endianness() === 'LE';

const logger = new Logger('Channel');

type Sent = {
	id: number;
	method: string;
	resolve: (
		data: ChannelRequestResponse | PromiseLike<ChannelRequestResponse>
	) => void;
	reject: (error: Error) => void;
	close: () => void;
};

const MESSAGE_MAX_LEN = 8388608;
const PAYLOAD_MAX_LEN = MESSAGE_MAX_LEN - 4;

export class Channel extends EnhancedEventEmitter {
	// Closed flag.
	#closed = false;

	// Unix Socket instance for sending messages to the worker process.
	readonly #producerSocket: Duplex;

	// Unix Socket instance for receiving messages to the worker process.
	readonly #consumerSocket: Duplex;

	// Next id for messages sent to the worker process.
	#nextId = 0;

	// Map of pending sent requests.
	readonly #sents: Map<number, Sent> = new Map();

	// Buffer for reading messages from the worker.
	#recvBuffer: Buffer = Buffer.alloc(0);

	// flatbuffers builder.
	#bufferBuilder: flatbuffers.Builder = new flatbuffers.Builder(1024);

	constructor({
		producerSocket,
		consumerSocket,
		pid,
	}: {
		producerSocket: Duplex;
		consumerSocket: Duplex;
		pid: number;
	}) {
		super();

		logger.debug('constructor()');

		this.#producerSocket = producerSocket;
		this.#consumerSocket = consumerSocket;

		// Read Channel responses/notifications from the worker.
		this.#consumerSocket.on('data', (buffer: Buffer) => {
			if (!this.#recvBuffer.length) {
				this.#recvBuffer = buffer;
			} else {
				this.#recvBuffer = Buffer.concat(
					[this.#recvBuffer, buffer],
					this.#recvBuffer.length + buffer.length
				);
			}

			if (this.#recvBuffer.length > PAYLOAD_MAX_LEN) {
				logger.error('receiving buffer is full, discarding all data in it');

				// Reset the buffer and exit.
				this.#recvBuffer = Buffer.alloc(0);

				return;
			}

			let msgStart = 0;

			while (true) {
				const readLen = this.#recvBuffer.length - msgStart;

				if (readLen < 4) {
					// Incomplete data.
					break;
				}

				const dataView = new DataView(
					this.#recvBuffer.buffer,
					this.#recvBuffer.byteOffset + msgStart
				);
				const msgLen = dataView.getUint32(0, IS_LITTLE_ENDIAN);

				if (readLen < 4 + msgLen) {
					// Incomplete data.
					break;
				}

				const payload = this.#recvBuffer.subarray(
					msgStart + 4,
					msgStart + 4 + msgLen
				);

				msgStart += 4 + msgLen;

				const buf = new flatbuffers.ByteBuffer(new Uint8Array(payload));
				const message = ChannelSocketMessage.getRootAsChannelSocketMessage(buf);

				try {
					switch (message.dataType()) {
						case ChannelSocketMessageBody.ChannelRequestResponse: {
							const response = new ChannelRequestResponse();

							message.data(response);

							this.processResponse(response);

							break;
						}

						case ChannelSocketMessageBody.ChannelNotification: {
							const notification = new ChannelNotification();

							message.data(notification);

							this.processNotification(notification);

							break;
						}

						case ChannelSocketMessageBody.ChannelSocketLog: {
							const log = new ChannelSocketLog();

							message.data(log);

							this.processLog(pid, log);

							break;
						}

						default: {
							warn(
								`worker[pid:${pid}] unexpected data: ${payload.toString(
									'utf8',
									1
								)}`
							);
						}
					}
				} catch (error) {
					logger.error(
						`received invalid message from the worker process: ${error}`
					);
				}
			}

			if (msgStart != 0) {
				this.#recvBuffer = this.#recvBuffer.slice(msgStart);
			}
		});

		this.#consumerSocket.on('end', () => {
			logger.debug('Consumer Channel ended by the worker process');
		});

		this.#consumerSocket.on('error', error => {
			logger.error(`Consumer Channel error: ${error}`);
		});

		this.#producerSocket.on('end', () => {
			logger.debug('Producer Channel ended by the worker process');
		});

		this.#producerSocket.on('error', error => {
			logger.error(`Producer Channel error: ${error}`);
		});
	}

	/**
	 * flatbuffer builder.
	 *
	 * NOTE: It must be retrieved once per message, right before building
	 * its body. Retrieving it again while building the same message silently
	 * wipes what was built so far.
	 * It's reset here so a new message always starts with a clean builder,
	 * which also recovers it if a previous build threw in the middle of the
	 * serialization (which would otherwise break every future message).
	 */
	get bufferBuilder(): flatbuffers.Builder {
		this.#bufferBuilder.clear();

		return this.#bufferBuilder;
	}

	close(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('close()');

		this.#closed = true;

		// Close every pending sent.
		for (const sent of this.#sents.values()) {
			sent.close();
		}

		// Remove event listeners but leave a fake 'error' hander to avoid
		// propagation.
		this.#consumerSocket.removeAllListeners('end');
		this.#consumerSocket.removeAllListeners('error');
		this.#consumerSocket.on('error', () => {});

		this.#producerSocket.removeAllListeners('end');
		this.#producerSocket.removeAllListeners('error');
		this.#producerSocket.on('error', () => {});

		// Destroy the sockets.
		try {
			this.#producerSocket.destroy();
		} catch (error) {}
		try {
			this.#consumerSocket.destroy();
		} catch (error) {}
	}

	notify(
		event: ChannelNotificationBody,
		bodyOffset: number,
		handlerId?: string
	): void {
		logger.debug(`notify() [event:${ChannelNotificationBody[event]}]`);

		if (this.#closed) {
			throw new WorkerClosedError(
				`Channel closed, cannot send notification [event:${ChannelNotificationBody[event]}]`
			);
		}

		const handlerIdOffset = this.#bufferBuilder.createString(handlerId ?? '');
		const notificationOffset = ChannelNotification.createChannelNotification(
			this.#bufferBuilder,
			handlerIdOffset,
			event,
			bodyOffset
		);
		const messageOffset = ChannelSocketMessage.createChannelSocketMessage(
			this.#bufferBuilder,
			ChannelSocketMessageBody.ChannelNotification,
			notificationOffset
		);

		// Finalizes the buffer and adds a 4 byte prefix with the size of the buffer.
		this.#bufferBuilder.finishSizePrefixed(messageOffset);

		// Create a new buffer with this data so multiple contiguous flatbuffers
		// do not point to the builder buffer overriding others info.
		const buffer = new Uint8Array(this.#bufferBuilder.asUint8Array());

		if (buffer.byteLength > MESSAGE_MAX_LEN) {
			logger.error(
				`notify() | notification too big [event:${ChannelNotificationBody[event]}]`
			);

			return;
		}

		try {
			// This may throw if closed or remote side ended.
			this.#producerSocket.write(buffer, 'binary');
		} catch (error) {
			logger.error(`notify() | sending notification failed: ${error}`);

			return;
		}
	}

	async request(
		method: ChannelRequestBody,
		bodyOffset: number,
		handlerId?: string
	): Promise<ChannelRequestResponse> {
		logger.debug(`request() [method:${ChannelRequestBody[method]}]`);

		if (this.#closed) {
			throw new WorkerClosedError(
				`Channel closed, cannot send request [method:${ChannelRequestBody[method]}]`
			);
		}

		if (this.#nextId < 4294967295) {
			++this.#nextId;
		} else {
			this.#nextId = 1;
		}

		const id = this.#nextId;
		const handlerIdOffset = this.#bufferBuilder.createString(handlerId ?? '');
		const requestOffset = ChannelRequest.createChannelRequest(
			this.#bufferBuilder,
			id,
			handlerIdOffset,
			method,
			bodyOffset
		);
		const messageOffset = ChannelSocketMessage.createChannelSocketMessage(
			this.#bufferBuilder,
			ChannelSocketMessageBody.ChannelRequest,
			requestOffset
		);

		// Finalizes the buffer and adds a 4 byte prefix with the size of the buffer.
		this.#bufferBuilder.finishSizePrefixed(messageOffset);

		// Create a new buffer with this data so multiple contiguous flatbuffers
		// do not point to the builder buffer overriding others info.
		const buffer = new Uint8Array(this.#bufferBuilder.asUint8Array());

		if (buffer.byteLength > MESSAGE_MAX_LEN) {
			throw new Error(`request too big [method:${ChannelRequestBody[method]}]`);
		}

		// This may throw if closed or remote side ended.
		this.#producerSocket.write(buffer, 'binary');

		return new Promise((pResolve, pReject) => {
			const sent: Sent = {
				id: id,
				method: ChannelRequestBody[method],
				resolve: data2 => {
					if (!this.#sents.delete(id)) {
						return;
					}

					pResolve(data2);
				},
				reject: error => {
					if (!this.#sents.delete(id)) {
						return;
					}

					pReject(error);
				},
				close: () => {
					pReject(
						new WorkerClosedError(
							`Channel closed, pending request aborted [method:${ChannelRequestBody[method]}, id:${id}]`
						)
					);
				},
			};

			// Add sent stuff to the map.
			this.#sents.set(id, sent);
		});
	}

	private processResponse(response: ChannelRequestResponse): void {
		const sent = this.#sents.get(response.id());

		if (!sent) {
			logger.error(
				`received response does not match any sent request [id:${response.id()}]`
			);

			return;
		}

		const error = response.error();

		if (!error) {
			logger.debug(`request succeeded [method:${sent.method}, id:${sent.id}]`);

			sent.resolve(response);

			return;
		}

		const reason = error.reason()!;

		logger.warn(
			`request failed [method:${sent.method}, id:${sent.id}]: ${reason}`
		);

		switch (error.type()) {
			case ChannelRequestErrorType.TYPE_ERROR: {
				sent.reject(new TypeError(reason));

				break;
			}

			case ChannelRequestErrorType.NOT_FOUND_ERROR: {
				sent.reject(new NotFoundError(reason));

				break;
			}

			default: {
				sent.reject(new Error(reason));
			}
		}
	}

	private processNotification(notification: ChannelNotification): void {
		// Due to how Promises work, it may happen that we receive a response
		// from the worker followed by a notification from the worker. If we
		// emit the notification immediately it may reach its target **before**
		// the response, destroying the ordered delivery. So we must wait a bit
		// here.
		// See https://github.com/versatica/mediasoup/issues/510
		setImmediate(() =>
			this.emit(
				notification.handlerId()!,
				notification.bodyType(),
				notification
			)
		);
	}

	private processLog(pid: number, log: ChannelSocketLog): void {
		const logData = log.data()!;

		switch (logData[0]) {
			// 'D' (a debug log).
			case 'D': {
				logger.debug(`[pid:${pid}] ${logData.slice(1)}`);

				break;
			}

			// 'W' (a warn log).
			case 'W': {
				logger.warn(`[pid:${pid}] ${logData.slice(1)}`);

				break;
			}

			// 'E' (a error log).
			case 'E': {
				logger.error(`[pid:${pid}] ${logData.slice(1)}`);

				break;
			}

			// 'X' (a dump log).
			case 'X': {
				info(logData.slice(1));

				break;
			}
		}
	}
}
