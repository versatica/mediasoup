export type RtpPacketDump = {
	payloadType: number;
	sequenceNumber: number;
	timestamp: number;
	marker: boolean;
	ssrc: number;
	size: number;
	payloadSize: number;
	mid?: string;
	rid?: string;
	rrid?: string;
	wideSequenceNumber?: number;
	isKeyFrame: boolean;
	spatialLayer?: number;
	temporalLayer?: number;
};

export type RtpStreamDump = {
	params: RtpStreamParams;
	score: number;
};

export type RtpStreamParams = {
	encodingIdx: number;
	ssrc: number;
	payloadType: number;
	mimeType: string;
	clockRate: number;
	rid?: string;
	cname: string;
	rtxSsrc?: number;
	rtxPayloadType?: number;
	useNack: boolean;
	usePli: boolean;
	useFir: boolean;
	useInBandFec: boolean;
	useDtx: boolean;
	spatialLayers: number;
	temporalLayers: number;
};
