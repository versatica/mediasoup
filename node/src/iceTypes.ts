import type { TransportProtocol } from './TransportTypes';

export type IceState =
	'new' | 'connected' | 'completed' | 'disconnected' | 'closed';

export type IceRole = 'controlled' | 'controlling';

export type IceCandidateType = 'host';

export type IceCandidateTcpType = 'passive';

export type IceCandidate = {
	foundation: string;
	priority: number;
	address: string;
	protocol: TransportProtocol;
	port: number;
	type: IceCandidateType;
	tcpType?: IceCandidateTcpType;
};

export type IceParameters = {
	usernameFragment: string;
	password: string;
	iceLite: boolean;
};
