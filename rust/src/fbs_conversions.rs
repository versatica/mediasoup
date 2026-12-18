//! Conversions between Rust and FlatBuffers data structures, with the same
//! functions, in the same order, as `node/src/fbsConversions.ts`.

use mediasoup_sys::fbs::rtc::ice;
use mediasoup_types::data_structures::{
    IceCandidate, IceCandidateTcpType, IceCandidateType, IceParameters, IceRole, IceState,
};

// ICE.

pub(crate) fn ice_state_from_fbs(state: ice::types::IceState) -> IceState {
    match state {
        ice::types::IceState::New => IceState::New,
        ice::types::IceState::Connected => IceState::Connected,
        ice::types::IceState::Completed => IceState::Completed,
        ice::types::IceState::Disconnected => IceState::Disconnected,
    }
}

pub(crate) fn ice_role_from_fbs(role: ice::types::IceRole) -> IceRole {
    match role {
        ice::types::IceRole::Controlled => IceRole::Controlled,
        ice::types::IceRole::Controlling => IceRole::Controlling,
    }
}

pub(crate) fn ice_candidate_type_from_fbs(
    candidate_type: ice::types::IceCandidateType,
) -> IceCandidateType {
    match candidate_type {
        ice::types::IceCandidateType::Host => IceCandidateType::Host,
    }
}

pub(crate) fn ice_candidate_tcp_type_from_fbs(
    tcp_type: ice::types::IceCandidateTcpType,
) -> IceCandidateTcpType {
    match tcp_type {
        ice::types::IceCandidateTcpType::Passive => IceCandidateTcpType::Passive,
    }
}

pub(crate) fn ice_candidate_from_fbs(candidate: &ice::IceCandidate) -> IceCandidate {
    IceCandidate {
        foundation: candidate.foundation.clone(),
        priority: candidate.priority,
        address: candidate.address.clone(),
        protocol: transport_protocol_from_fbs(candidate.protocol),
        port: candidate.port,
        r#type: ice_candidate_type_from_fbs(candidate.type_),
        tcp_type: candidate.tcp_type.map(ice_candidate_tcp_type_from_fbs),
    }
}

pub(crate) fn ice_parameters_from_fbs(parameters: &ice::types::IceParameters) -> IceParameters {
    IceParameters {
        username_fragment: parameters.username_fragment.clone(),
        password: parameters.password.clone(),
        ice_lite: parameters.ice_lite,
    }
}
