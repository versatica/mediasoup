use super::*;

#[test]
fn parse_scalability_mode_succeeds() {
    assert_eq!(
        parse_scalability_mode(Some("L1T3")),
        ScalabilityMode {
            spatial_layers: 1,
            temporal_layers: 3,
            ksvc: false,
        }
    );

    assert_eq!(
        parse_scalability_mode(Some("L3T2_KEY")),
        ScalabilityMode {
            spatial_layers: 3,
            temporal_layers: 2,
            ksvc: true,
        }
    );

    assert_eq!(
        parse_scalability_mode(Some("S2T3")),
        ScalabilityMode {
            spatial_layers: 2,
            temporal_layers: 3,
            ksvc: false,
        }
    );

    assert_eq!(
        parse_scalability_mode(Some("foo")),
        ScalabilityMode {
            spatial_layers: 1,
            temporal_layers: 1,
            ksvc: false,
        }
    );

    assert_eq!(
        parse_scalability_mode(None),
        ScalabilityMode {
            spatial_layers: 1,
            temporal_layers: 1,
            ksvc: false,
        }
    );

    assert_eq!(
        parse_scalability_mode(Some("S0T3")),
        ScalabilityMode {
            spatial_layers: 1,
            temporal_layers: 1,
            ksvc: false,
        }
    );

    assert_eq!(
        parse_scalability_mode(Some("S1T0")),
        ScalabilityMode {
            spatial_layers: 1,
            temporal_layers: 1,
            ksvc: false,
        }
    );

    assert_eq!(
        parse_scalability_mode(Some("L20T3")),
        ScalabilityMode {
            spatial_layers: 20,
            temporal_layers: 3,
            ksvc: false,
        }
    );

    assert_eq!(
        parse_scalability_mode(Some("S200T3")),
        ScalabilityMode {
            spatial_layers: 1,
            temporal_layers: 1,
            ksvc: false,
        }
    );

    assert_eq!(
        parse_scalability_mode(Some("L4T7_KEY_SHIFT")),
        ScalabilityMode {
            spatial_layers: 4,
            temporal_layers: 7,
            ksvc: true,
        }
    );
}
