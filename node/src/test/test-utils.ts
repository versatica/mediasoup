import * as utils from '../utils';

test('parseScalabilityMode() succeeds', () => {
	expect(utils.parseScalabilityMode('L1T3')).toEqual({
		spatialLayers: 1,
		temporalLayers: 3,
		ksvc: false,
	});

	expect(utils.parseScalabilityMode('L3T2_KEY')).toEqual({
		spatialLayers: 3,
		temporalLayers: 2,
		ksvc: true,
	});

	expect(utils.parseScalabilityMode('S2T3')).toEqual({
		spatialLayers: 2,
		temporalLayers: 3,
		ksvc: false,
	});

	expect(utils.parseScalabilityMode('foo')).toEqual({
		spatialLayers: 1,
		temporalLayers: 1,
		ksvc: false,
	});

	expect(utils.parseScalabilityMode(undefined)).toEqual({
		spatialLayers: 1,
		temporalLayers: 1,
		ksvc: false,
	});

	expect(utils.parseScalabilityMode('S0T3')).toEqual({
		spatialLayers: 1,
		temporalLayers: 1,
		ksvc: false,
	});

	expect(utils.parseScalabilityMode('S1T0')).toEqual({
		spatialLayers: 1,
		temporalLayers: 1,
		ksvc: false,
	});

	expect(utils.parseScalabilityMode('L20T3')).toEqual({
		spatialLayers: 20,
		temporalLayers: 3,
		ksvc: false,
	});

	expect(utils.parseScalabilityMode('S200T3')).toEqual({
		spatialLayers: 1,
		temporalLayers: 1,
		ksvc: false,
	});

	expect(utils.parseScalabilityMode('L4T7_KEY_SHIFT')).toEqual({
		spatialLayers: 4,
		temporalLayers: 7,
		ksvc: true,
	});
});
