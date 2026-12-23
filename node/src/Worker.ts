// NOTE: Must import `process` using default import otherwise we get the
// `process` namespace and it doesn't have `removeListener()`.
import process from 'node:process';
import * as path from 'node:path';
import type { Duplex } from 'node:stream';
import { spawn, ChildProcess } from 'node:child_process';
import { version } from './';
import { Logger } from './Logger';
import { EnhancedEventEmitter } from './enhancedEvents';
import { Channel } from './Channel';
import type {
	WorkerSettings,
	WorkerUpdateableSettings,
	WorkerResourceUsage,
	WorkerDump,
	WorkerEvents,
	WorkerObserver,
	WorkerObserverEvents,
	Worker,
} from './WorkerTypes';
import type { RouterOptions, Router } from './RouterTypes';
import { RouterImpl } from './Router';
import type { WebRtcServerOptions, WebRtcServer } from './WebRtcServerTypes';
import { WebRtcServerImpl } from './WebRtcServer';
import type { RouterRtpCodecCapability } from './rtpTypes';
import type { AppData } from './types';
import * as utils from './utils';
import * as ortc from './ortc';
import * as fbsConversions from './fbsConversions';
import type { ChannelNotification as FbsChannelNotification } from './fbs/channel/channel-notification';
import { ChannelNotificationBody as FbsChannelNotificationBody } from './fbs/channel/channel-notification-body';
import { ChannelRequestBody as FbsChannelRequestBody } from './fbs/channel/channel-request-body';
import { WorkerCloseNotification as FbsWorkerCloseNotification } from './fbs/worker-close-notification';
import { WorkerCreateRouterRequestT as FbsWorkerCreateRouterRequestT } from './fbs/worker-create-router-request';
import { WorkerCreateWebRtcServerRequestT as FbsWorkerCreateWebRtcServerRequestT } from './fbs/worker-create-web-rtc-server-request';
import { WorkerDump as FbsWorkerDump } from './fbs/worker-dump';
import { WorkerDumpRequest as FbsWorkerDumpRequest } from './fbs/worker-dump-request';
import { WorkerGetResourceUsageRequest as FbsWorkerGetResourceUsageRequest } from './fbs/worker-get-resource-usage-request';
import { WorkerGetResourceUsageResponse as FbsWorkerGetResourceUsageResponse } from './fbs/worker-get-resource-usage-response';
import { WorkerUpdateSettingsRequest as FbsWorkerUpdateSettingsRequest } from './fbs/worker-update-settings-request';

const logger = new Logger('Worker');
const workerLogger = new Logger('Worker');

export const defaultWorkerBin: string = getDefaultWorkerBin();

export class WorkerImpl<WorkerAppData extends AppData = AppData>
	extends EnhancedEventEmitter<WorkerEvents>
	implements Worker
{
	// mediasoup-worker child process.
	#child: ChildProcess;

	// Worker process PID.
	readonly #pid: number;

	// Channel instance.
	readonly #channel: Channel;

	// Closed flag.
	#closed = false;

	// Died dlag.
	#died = false;

	// Worker process closed flag.
	#subprocessClosed = false;

	// Custom app data.
	#appData: WorkerAppData;

	// Routers set.
	readonly #routers: Set<Router> = new Set();

	// WebRtcServers set.
	readonly #webRtcServers: Set<WebRtcServer> = new Set();

	// Observer instance.
	readonly #observer: WorkerObserver =
		new EnhancedEventEmitter<WorkerObserverEvents>();

	constructor({
		logLevel,
		logTags,
		rtcMinPort,
		rtcMaxPort,
		dtlsCertificateFile,
		dtlsPrivateKeyFile,
		workerBin,
		appData,
	}: WorkerSettings<WorkerAppData>) {
		super();

		logger.debug('constructor()');

		workerBin = workerBin ?? defaultWorkerBin;

		let spawnBin = workerBin;
		let spawnArgs: string[] = [];

		if (process.env['MEDIASOUP_USE_VALGRIND'] === 'true') {
			spawnBin = process.env['MEDIASOUP_VALGRIND_BIN'] ?? 'valgrind';

			if (process.env['MEDIASOUP_VALGRIND_OPTIONS']) {
				spawnArgs = spawnArgs.concat(
					process.env['MEDIASOUP_VALGRIND_OPTIONS'].split(/\s+/)
				);
			}

			spawnArgs.push(workerBin);
		}

		if (typeof logLevel === 'string' && logLevel) {
			spawnArgs.push(`--logLevel=${logLevel}`);
		}

		for (const logTag of Array.isArray(logTags) ? logTags : []) {
			if (typeof logTag === 'string' && logTag) {
				spawnArgs.push(`--logTag=${logTag}`);
			}
		}

		if (typeof rtcMinPort === 'number' && !Number.isNaN(rtcMinPort)) {
			spawnArgs.push(`--rtcMinPort=${rtcMinPort}`);
		}

		if (typeof rtcMaxPort === 'number' && !Number.isNaN(rtcMaxPort)) {
			spawnArgs.push(`--rtcMaxPort=${rtcMaxPort}`);
		}

		if (typeof dtlsCertificateFile === 'string' && dtlsCertificateFile) {
			spawnArgs.push(`--dtlsCertificateFile=${dtlsCertificateFile}`);
		}

		if (typeof dtlsPrivateKeyFile === 'string' && dtlsPrivateKeyFile) {
			spawnArgs.push(`--dtlsPrivateKeyFile=${dtlsPrivateKeyFile}`);
		}

		logger.debug(`spawning worker process: ${spawnBin} ${spawnArgs.join(' ')}`);

		this.#child = spawn(
			// command
			spawnBin,
			// args
			spawnArgs,
			// options
			{
				env: {
					MEDIASOUP_VERSION: version,
					// Let the worker process inherit all environment variables, useful
					// if a custom and not in the path GCC is used so the user can set
					// LD_LIBRARY_PATH environment variable for runtime.
					...process.env,
				},

				detached: false,

				// fd 0 (stdin)   : Just ignore it.
				// fd 1 (stdout)  : Pipe it for 3rd libraries that log their own stuff.
				// fd 2 (stderr)  : Same as stdout.
				// fd 3 (channel) : Producer Channel fd.
				// fd 4 (channel) : Consumer Channel fd.
				stdio: ['ignore', 'pipe', 'pipe', 'pipe', 'pipe'],
				windowsHide: true,
			}
		);

		this.#pid = this.#child.pid!;

		this.#channel = new Channel({
			producerSocket: this.#child.stdio[3] as Duplex,
			consumerSocket: this.#child.stdio[4] as Duplex,
			pid: this.#pid,
		});

		this.#appData = appData ?? ({} as WorkerAppData);

		let spawnDone = false;

		// Listen for 'running' notification.
		this.#channel.once(
			String(this.#pid),
			(notification: FbsChannelNotification) => {
				if (
					!spawnDone &&
					notification.bodyType() === FbsChannelNotificationBody.WorkerRunning
				) {
					spawnDone = true;

					logger.debug(`worker process running [pid:${this.#pid}]`);

					this.emit('@success');
				}
			}
		);

		this.#child.on('exit', (code, signal) => {
			// If closed by ourselves, do nothing.
			if (this.#closed) {
				return;
			}

			if (!spawnDone) {
				spawnDone = true;

				if (code === 42) {
					logger.error(
						`worker process failed due to wrong settings [pid:${this.#pid}]`
					);

					this.close();
					this.emit('@failure', new TypeError('wrong settings'));
				} else {
					logger.error(
						`worker process failed unexpectedly [pid:${this.#pid}, code:${code}, signal:${signal}]`
					);

					this.close();
					this.emit(
						'@failure',
						new Error(`[pid:${this.#pid}, code:${code}, signal:${signal}]`)
					);
				}
			} else {
				logger.error(
					`worker process died unexpectedly [pid:${this.#pid}, code:${code}, signal:${signal}]`
				);

				this.workerDied(
					new Error(`[pid:${this.#pid}, code:${code}, signal:${signal}]`)
				);
			}
		});

		this.#child.on('error', error => {
			// If closed by ourselves, do nothing.
			if (this.#closed) {
				return;
			}

			if (!spawnDone) {
				spawnDone = true;

				logger.error(
					`worker process failed [pid:${this.#pid}]: ${error.message}`
				);

				this.close();
				this.emit('@failure', new Error(error.message));
			} else {
				logger.error(
					`worker process error [pid:${this.#pid}]: ${error.message}`
				);

				this.workerDied(error);
			}
		});

		this.#child.on('close', (code, signal) => {
			logger.debug(
				`worker process closed [pid:${this.#pid}, code:${code}, signal:${signal}]`
			);

			if (!this.#subprocessClosed) {
				this.#subprocessClosed = true;

				logger.debug(`emitting 'subprocessclose' event`);

				this.safeEmit('subprocessclose');
			}
		});

		// Be ready for 3rd party worker libraries logging to stdout.
		this.#child.stdout!.on('data', buffer => {
			for (const line of buffer.toString('utf8').split('\n')) {
				if (line) {
					workerLogger.debug(`(stdout) ${line}`);
				}
			}
		});

		// In case of a worker bug, mediasoup will log to stderr.
		this.#child.stderr!.on('data', buffer => {
			for (const line of buffer.toString('utf8').split('\n')) {
				if (line) {
					workerLogger.error(`(stderr) ${line}`);
				}
			}
		});

		// NOTE: Avoid "Possible EventEmitter memory leak detected" Node warning.
		const processListenerCount = process.getMaxListeners();

		if (processListenerCount >= 10) {
			process.setMaxListeners(processListenerCount + 2);
		}

		process.once('SIGINT', this.onSignal);
		process.once('SIGTERM', this.onSignal);

		this.handleListenerError();
	}

	get pid(): number {
		return this.#pid;
	}

	get closed(): boolean {
		return this.#closed;
	}

	get died(): boolean {
		return this.#died;
	}

	get subprocessClosed(): boolean {
		return this.#subprocessClosed;
	}

	get appData(): WorkerAppData {
		return this.#appData;
	}

	set appData(appData: WorkerAppData) {
		this.#appData = appData;
	}

	get observer(): WorkerObserver {
		return this.#observer;
	}

	/**
	 * Just for testing purposes.
	 */
	get routersForTesting(): Set<Router> {
		return this.#routers;
	}

	/**
	 * Just for testing purposes.
	 */
	get webRtcServersForTesting(): Set<WebRtcServer> {
		return this.#webRtcServers;
	}

	close(): void {
		if (this.#closed) {
			return;
		}

		logger.debug('close()');

		this.#closed = true;

		process.removeListener('SIGINT', this.onSignal);
		process.removeListener('SIGTERM', this.onSignal);

		// Close every Router.
		for (const router of this.#routers) {
			router.workerClosed();
		}
		this.#routers.clear();

		// Close every WebRtcServer.
		for (const webRtcServer of this.#webRtcServers) {
			webRtcServer.workerClosed();
		}
		this.#webRtcServers.clear();

		// Send notification to worker process.
		this.#channel.notify(
			FbsChannelNotificationBody.WorkerClose,
			FbsWorkerCloseNotification.createWorkerCloseNotification(
				this.#channel.bufferBuilder
			)
		);

		// Close the Channel instance now.
		this.#channel.close();

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	async dump(): Promise<WorkerDump> {
		logger.debug('dump()');

		// Send the request and wait for the response.
		const response = await this.#channel.request(
			FbsChannelRequestBody.WorkerDump,
			FbsWorkerDumpRequest.createWorkerDumpRequest(this.#channel.bufferBuilder)
		);

		/* Decode Response. */
		const dump = new FbsWorkerDump();

		response.body(dump);

		return fbsConversions.workerDumpFromFbs(dump);
	}

	async getResourceUsage(): Promise<WorkerResourceUsage> {
		logger.debug('getResourceUsage()');

		const response = await this.#channel.request(
			FbsChannelRequestBody.WorkerGetResourceUsage,
			FbsWorkerGetResourceUsageRequest.createWorkerGetResourceUsageRequest(
				this.#channel.bufferBuilder
			)
		);

		/* Decode Response. */
		const resourceUsage = new FbsWorkerGetResourceUsageResponse();

		response.body(resourceUsage);

		return fbsConversions.workerResourceUsageFromFbs(resourceUsage);
	}

	async updateSettings({
		logLevel,
		logTags,
	}: WorkerUpdateableSettings<WorkerAppData> = {}): Promise<void> {
		logger.debug('updateSettings()');

		/* Build Request. */
		const builder = this.#channel.bufferBuilder;

		// Only the given fields are added to the request, so the worker keeps the
		// current value of the others.
		const logLevelOffset =
			logLevel !== undefined ? builder.createString(logLevel) : undefined;
		const logTagsOffset =
			logTags !== undefined
				? FbsWorkerUpdateSettingsRequest.createLogTagsVector(
						builder,
						logTags.map((logTag): number => builder.createString(logTag))
					)
				: undefined;

		FbsWorkerUpdateSettingsRequest.startWorkerUpdateSettingsRequest(builder);

		if (logLevelOffset !== undefined) {
			FbsWorkerUpdateSettingsRequest.addLogLevel(builder, logLevelOffset);
		}

		if (logTagsOffset !== undefined) {
			FbsWorkerUpdateSettingsRequest.addLogTags(builder, logTagsOffset);
		}

		const requestOffset =
			FbsWorkerUpdateSettingsRequest.endWorkerUpdateSettingsRequest(builder);

		await this.#channel.request(
			FbsChannelRequestBody.WorkerUpdateSettings,
			requestOffset
		);
	}

	async createRouter<RouterAppData extends AppData = AppData>({
		mediaCodecs,
		appData,
	}: RouterOptions<RouterAppData> = {}): Promise<Router<RouterAppData>> {
		logger.debug('createRouter()');

		if (appData && typeof appData !== 'object') {
			throw new TypeError('if given, appData must be an object');
		}

		// Clone given media codecs to not modify input data.
		const clonedMediaCodecs = utils.clone<
			RouterRtpCodecCapability[] | undefined
		>(mediaCodecs);

		// This may throw.
		const rtpCapabilities =
			ortc.generateRouterRtpCapabilities(clonedMediaCodecs);

		const routerId = utils.generateUUIDv4();

		/* Build Request. */
		const requestOffset = new FbsWorkerCreateRouterRequestT(routerId).pack(
			this.#channel.bufferBuilder
		);

		await this.#channel.request(
			FbsChannelRequestBody.WorkerCreateRouter,
			requestOffset
		);

		const data = { rtpCapabilities };
		const router: Router<RouterAppData> = new RouterImpl({
			internal: {
				routerId,
			},
			data,
			channel: this.#channel,
			appData,
		});

		this.#routers.add(router);
		router.on('@close', () => this.#routers.delete(router));

		// Emit observer event.
		this.#observer.safeEmit('newrouter', router);

		return router;
	}

	async createWebRtcServer<WebRtcServerAppData extends AppData = AppData>({
		listenInfos,
		appData,
	}: WebRtcServerOptions<WebRtcServerAppData>): Promise<
		WebRtcServer<WebRtcServerAppData>
	> {
		logger.debug('createWebRtcServer()');

		if (appData && typeof appData !== 'object') {
			throw new TypeError('if given, appData must be an object');
		}

		const webRtcServerId = utils.generateUUIDv4();

		/* Build Request. */
		const fbsListenInfos = listenInfos.map(listenInfo =>
			fbsConversions.transportListenInfoToFbs(listenInfo)
		);
		const requestOffset = new FbsWorkerCreateWebRtcServerRequestT(
			webRtcServerId,
			fbsListenInfos
		).pack(this.#channel.bufferBuilder);

		await this.#channel.request(
			FbsChannelRequestBody.WorkerCreateWebRtcServer,
			requestOffset
		);

		const webRtcServer: WebRtcServer<WebRtcServerAppData> =
			new WebRtcServerImpl({
				internal: { webRtcServerId },
				channel: this.#channel,
				appData,
			});

		this.#webRtcServers.add(webRtcServer);
		webRtcServer.on('@close', () => this.#webRtcServers.delete(webRtcServer));

		// Emit observer event.
		this.#observer.safeEmit('newwebrtcserver', webRtcServer);

		return webRtcServer;
	}

	private workerDied(error: Error): void {
		if (this.#closed) {
			return;
		}

		logger.debug(`workerDied() [error:${error.toString()}]`);

		this.#closed = true;
		this.#subprocessClosed = true;
		this.#died = true;

		// Close the Channel instance.
		this.#channel.close();

		// Close every Router.
		for (const router of this.#routers) {
			router.workerClosed();
		}
		this.#routers.clear();

		// Close every WebRtcServer.
		for (const webRtcServer of this.#webRtcServers) {
			webRtcServer.workerClosed();
		}
		this.#webRtcServers.clear();

		logger.debug(`workerDied() | emitting 'died' and 'subprocessclose' events`);

		this.safeEmit('died', error);
		this.safeEmit('subprocessclose');

		// Emit observer event.
		this.#observer.safeEmit('close');
	}

	private handleListenerError(): void {
		this.on('listenererror', (eventName, error) => {
			logger.error(
				`event listener threw an error [eventName:${eventName}]:`,
				error
			);
		});
	}

	// NOTE: Arrow method on purpose.
	private onSignal = (signal: 'SIGINT' | 'SIGTERM'): void => {
		logger.debug(
			`signal received, closing the worker process [pid:${this.#pid}, signal:${signal}]`
		);

		this.close();
	};
}

function getDefaultWorkerBin(): string {
	// If MEDIASOUP_WORKER_BIN env is given, use it as worker binary.
	if (process.env['MEDIASOUP_WORKER_BIN']) {
		logger.debug(
			`getDefaultWorkerBin() | using MEDIASOUP_WORKER_BIN environment variable: ${process.env['MEDIASOUP_WORKER_BIN']}`
		);

		return process.env['MEDIASOUP_WORKER_BIN'];
	}

	// Obtain the path of the mediasoup module.
	let mediasoupModulePath: string | undefined;

	try {
		// NOTE: This will throw `MODULE_NOT_FOUND` if mediasoup is installed
		// globally.
		mediasoupModulePath = require.resolve('mediasoup');

		// NOTE: Returned path will include 'node/lib/index.js' since that's the
		// main entry point in package.json, so remove it.
		mediasoupModulePath = path.join(
			path.dirname(mediasoupModulePath),
			'..',
			'..'
		);
	} catch (error) {
		logger.warn(
			`getDefaultWorkerBin() | require.resolve('mediasoup') failed, using __dirname: ${error}`
		);

		// mediasoup module path is two folders above this file.
		mediasoupModulePath = path.join(__dirname, '..', '..');
	}

	// If env MEDIASOUP_BUILDTYPE is 'Debug' use the Debug binary. Otherwise use
	// the Release binary.
	const buildType: 'Release' | 'Debug' =
		process.env['MEDIASOUP_BUILDTYPE'] === 'Debug' ? 'Debug' : 'Release';

	const defaultWorkerBinPath = path.join(
		mediasoupModulePath,
		'worker',
		'out',
		buildType,
		'mediasoup-worker'
	);

	logger.debug(
		`getDefaultWorkerBin() | detected worker binary path: ${defaultWorkerBinPath}`
	);

	return defaultWorkerBinPath;
}
