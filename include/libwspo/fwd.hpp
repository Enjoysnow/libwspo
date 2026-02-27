#ifndef LIBWSPO_FWD_HPP
#define LIBWSPO_FWD_HPP

#include <cstdint>

namespace libwspo {

// ── Enumerations ────────────────────────────────────────────────────────────
enum class opcode    : std::uint8_t;
enum class status_code : std::uint16_t;
enum class errc      : std::uint8_t;

// ── Core data structures ────────────────────────────────────────────────────
struct frame_header;
struct parse_result;
struct close_info;

// ── Handshake ───────────────────────────────────────────────────────────────
struct client_request_info;
struct handshake_result;

// ── Message ─────────────────────────────────────────────────────────────────
struct message_info;

// ── Extensions ──────────────────────────────────────────────────────────────
struct extension_param;

// ── Classes ─────────────────────────────────────────────────────────────────
class utf8_validator;
class frame_parser;
class message_assembler;
class message_splitter;
class close_state_machine;
class frame_buffer;

#ifdef LIBWSPO_HAS_DEFLATE
class deflate_extension;
#endif

} // namespace libwspo

#endif // LIBWSPO_FWD_HPP
