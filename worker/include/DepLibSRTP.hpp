#ifndef MS_DEP_LIBSRTP_HPP
#define MS_DEP_LIBSRTP_HPP

#include "common.hpp"
#include <srtp.h>
#include <string_view>

class DepLibSRTP
{
public:
	static void ClassInit();

	static void ClassDestroy();

	static bool IsError(srtp_err_status_t code)
	{
		return (code != srtp_err_status_ok);
	}

	/**
	 * @remarks
	 * - Must always be in sync with `srtp_err_status_t` in srtp.h in libsrtp:
	 *   https://github.com/cisco/libsrtp/blob/main/include/srtp.h
	 */
	static constexpr std::string_view ErrorCodeToString(srtp_err_status_t code)
	{
		switch (code)
		{
			case srtp_err_status_ok:
			{
				return "nothing to report";
			}

			case srtp_err_status_fail:
			{
				return "unspecified failure";
			}

			case srtp_err_status_bad_param:
			{
				return "unsupported parameter";
			}

			case srtp_err_status_alloc_fail:
			{
				return "couldn't allocate memory";
			}

			case srtp_err_status_dealloc_fail:
			{
				return "couldn't deallocate properly";
			}

			case srtp_err_status_init_fail:
			{
				return "couldn't initialize";
			}

			case srtp_err_status_terminus:
			{
				return "can't process as much data as requested";
			}

			case srtp_err_status_auth_fail:
			{
				return "authentication failure";
			}

			case srtp_err_status_cipher_fail:
			{
				return "cipher failure";
			}

			case srtp_err_status_replay_fail:
			{
				return "replay check failed (bad index)";
			}

			case srtp_err_status_replay_old:
			{
				return "replay check failed (index too old)";
			}

			case srtp_err_status_algo_fail:
			{
				return "algorithm failed test routine";
			}

			case srtp_err_status_no_such_op:
			{
				return "unsupported operation";
			}

			case srtp_err_status_no_ctx:
			{
				return "no appropriate context found";
			}

			case srtp_err_status_cant_check:
			{
				return "unable to perform desired validation";
			}

			case srtp_err_status_key_expired:
			{
				return "can't use key any more";
			}

			case srtp_err_status_socket_err:
			{
				return "error in use of socket";
			}

			case srtp_err_status_signal_err:
			{
				return "error in use POSIX signals";
			}

			case srtp_err_status_nonce_bad:
			{
				return "nonce check failed";
			}

			case srtp_err_status_read_fail:
			{
				return "couldn't read data";
			}

			case srtp_err_status_write_fail:
			{
				return "couldn't write data";
			}

			case srtp_err_status_parse_err:
			{
				return "error parsing data";
			}

			case srtp_err_status_encode_err:
			{
				return "error encoding data";
			}

			case srtp_err_status_semaphore_err:
			{
				return "error while using semaphores";
			}

			case srtp_err_status_pfkey_err:
			{
				return "error while using pfkey";
			}

			case srtp_err_status_bad_mki:
			{
				return "error MKI present in packet is invalid";
			}

			case srtp_err_status_pkt_idx_old:
			{
				return "packet index is too old to consider";
			}

			case srtp_err_status_pkt_idx_adv:
			{
				return "packet index advanced, reset needed";
			}

			case srtp_err_status_buffer_small:
			{
				return "out buffer is too small";
			}

			case srtp_err_status_cryptex_err:
			{
				return "unsupported cryptex operation";
			}

			default:
			{
				return "unknown libsrtp error";
			}
		}
	}
};

#endif
