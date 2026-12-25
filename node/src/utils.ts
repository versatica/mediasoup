import { randomUUID, randomBytes, randomInt } from 'node:crypto';
import type { ScalabilityMode } from './rtpTypes';

const ScalabilityModeRegex = new RegExp(
	'^[LS]([1-9]\\d{0,1})T([1-9]\\d{0,1})(_KEY)?'
);

/**
 * Clones the given value.
 */
export function clone<T>(value: T): T {
	if (value === undefined) {
		return undefined as unknown as T;
	} else if (Number.isNaN(value)) {
		return NaN as unknown as T;
	} else if (typeof structuredClone === 'function') {
		// Available in Node >= 18.
		return structuredClone(value);
	} else {
		return JSON.parse(JSON.stringify(value));
	}
}

/**
 * Generates a random UUID v4.
 */
export function generateUUIDv4(): string {
	return randomUUID();
}

/**
 * Generates a random RTCP CNAME as RFC 7022 recommends: 96 random bits
 * encoded in Base64 (16 characters).
 */
export function generateCname(): string {
	return randomBytes(12).toString('base64');
}

/**
 * Generates a random positive integer.
 */
export function generateSsrc(): number {
	return randomInt(100_000_000, 999_999_999);
}

/**
 * Whether the given value is a number that can be safely given to an uint64
 * field in FlatBuffers: an integer, not negative and not bigger than
 * Number.MAX_SAFE_INTEGER (which always fits in an uint64).
 */
export function isSafeUnsignedInteger(value: unknown): value is number {
	return typeof value === 'number' && Number.isSafeInteger(value) && value >= 0;
}

/**
 * Whether the given value is a number that can be safely given to an uint16
 * field in FlatBuffers: an integer between 0 and 65535.
 */
export function isSafeUint16(value: unknown): value is number {
	return (
		typeof value === 'number' &&
		Number.isInteger(value) &&
		value >= 0 &&
		value <= 65535
	);
}

/**
 * Whether the given value is a number that can be safely given to an int32
 * field in FlatBuffers: an integer between -2^31 and 2^31 - 1.
 */
export function isSafeInt32(value: unknown): value is number {
	return (
		typeof value === 'number' &&
		Number.isInteger(value) &&
		value >= -(2 ** 31) &&
		value <= 2 ** 31 - 1
	);
}

/**
 * Make an object or array recursively immutable.
 * https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Global_Objects/Object/freeze.
 */
export function deepFreeze<T>(data: T): T {
	// Retrieve the property names defined on object.
	const propNames = Reflect.ownKeys(data as Record<string, unknown>);

	// Freeze properties before freezing self.
	for (const name of propNames) {
		// eslint-disable-next-line @typescript-eslint/no-explicit-any
		const value = (data as any)[name];

		if ((value && typeof value === 'object') || typeof value === 'function') {
			deepFreeze(value);
		}
	}

	return Object.freeze(data);
}

/**
 * Parses the given scalability mode (e.g. 'L1T3') into its number of spatial
 * and temporal layers and whether it is K-SVC. If not given or invalid, it
 * returns one spatial and one temporal layer.
 */
export function parseScalabilityMode(
	scalabilityMode?: string
): ScalabilityMode {
	const match = ScalabilityModeRegex.exec(scalabilityMode ?? '');

	if (match) {
		return {
			spatialLayers: Number(match[1]),
			temporalLayers: Number(match[2]),
			ksvc: Boolean(match[3]),
		};
	} else {
		return {
			spatialLayers: 1,
			temporalLayers: 1,
			ksvc: false,
		};
	}
}
