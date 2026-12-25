export type DtlsState =
	'new' | 'connecting' | 'connected' | 'failed' | 'closed';

export type DtlsRole = 'auto' | 'client' | 'server';

/**
 * The hash function algorithm (as defined in the "Hash function Textual Names"
 * registry initially specified in RFC 4572 Section 8).
 */
export type DtlsFingerprintAlgorithm =
	'sha-1' | 'sha-224' | 'sha-256' | 'sha-384' | 'sha-512';

/**
 * The hash function algorithm and its corresponding certificate fingerprint
 * value (in lowercase hex string as expressed utilizing the syntax of
 * "fingerprint" in RFC 4572 Section 5).
 */
export type DtlsFingerprint = {
	algorithm: DtlsFingerprintAlgorithm;
	value: string;
};

export type DtlsParameters = {
	role?: DtlsRole;
	fingerprints: DtlsFingerprint[];
};
