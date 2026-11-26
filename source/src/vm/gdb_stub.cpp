
/*
	Skelton for retropc emulator

	Author : shiranui.deco
	Date   : 2026.11.26 -

	[ gdb stub ]
*/

#ifdef _WIN32
#ifndef _WINSOCK_DEPRECATED_NO_WARNINGS
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

#include "../emu.h"
#include "mc6809.h"
#include "gdb_stub.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#endif

#include "fm7/fm7.h"

namespace {

#ifdef _WIN32
typedef SOCKET native_sock_t;
static const uintptr_t kInvalidSock = static_cast<uintptr_t>(INVALID_SOCKET);
#else
typedef int native_sock_t;
static const uintptr_t kInvalidSock = static_cast<uintptr_t>(-1);
#endif

native_sock_t to_native(uintptr_t h) {
	return static_cast<native_sock_t>(h);
}

uintptr_t from_native(native_sock_t s) {
	return static_cast<uintptr_t>(s);
}

int last_sock_err() {
#ifdef _WIN32
	return WSAGetLastError();
#else
	return errno;
#endif
}

bool is_would_block(int err) {
#ifdef _WIN32
	return err == WSAEWOULDBLOCK;
#else
	return err == EAGAIN || err == EWOULDBLOCK || err == EINPROGRESS;
#endif
}

void sleep_ms(int ms) {
#ifdef _WIN32
	Sleep(ms);
#else
	usleep(ms * 1000);
#endif
}

void set_nonblocking(uintptr_t h) {
	native_sock_t s = to_native(h);
#ifdef _WIN32
	u_long mode = 1;
	ioctlsocket(s, FIONBIO, &mode);
#else
	int flags = fcntl(s, F_GETFL, 0);
	if (flags >= 0) {
		fcntl(s, F_SETFL, flags | O_NONBLOCK);
	}
#endif
}

void set_nodelay(uintptr_t h) {
	native_sock_t s = to_native(h);
	int opt = 1;
#ifdef _WIN32
	setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&opt), sizeof(opt));
#else
	setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &opt, sizeof(opt));
#endif
}

void close_socket_handle(uintptr_t h) {
	if (h == kInvalidSock) return;
	native_sock_t s = to_native(h);
#ifdef _WIN32
	closesocket(s);
#else
	close(s);
#endif
}

} // namespace

MC6809GdbStub::MC6809GdbStub(MC6809* cpu, uint16_t port)
	: cpu_(cpu),
	  port_(port),
	  enabled_(false),
	  wsa_initialized_(false),
	  listen_sock_(kInvalidSock),
	  client_sock_(kInvalidSock),
	  state_(STATE_RUNNING),
	  pending_stop_reply_(false),
	  last_signal_(0x05) {
}

MC6809GdbStub::~MC6809GdbStub() {
	stop();
}

bool MC6809GdbStub::start() {
	if (!cpu_ || enabled_) return enabled_;

#ifdef _WIN32
	WSADATA wsa_data;
	if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
		return false;
	}
	wsa_initialized_ = true;
#endif

	native_sock_t ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	listen_sock_ = from_native(ls);
	if (listen_sock_ == kInvalidSock) {
		stop();
		return false;
	}

	int reuse = 1;
#ifdef _WIN32
	setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
#else
	setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
#endif
	set_nodelay(listen_sock_);
	set_nonblocking(listen_sock_);

	sockaddr_in addr;
	std::memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_ANY);
	addr.sin_port = htons(port_);

	if (bind(ls, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
		stop();
		return false;
	}

	if (listen(ls, 1) != 0) {
		stop();
		return false;
	}

	enabled_ = true;
	state_ = STATE_RUNNING;
	pending_stop_reply_ = false;
	return true;
}

void MC6809GdbStub::stop() {
	close_client();
	close_listen();
#ifdef _WIN32
	if (wsa_initialized_) {
		WSACleanup();
		wsa_initialized_ = false;
	}
#endif
	enabled_ = false;
}

void MC6809GdbStub::close_client() {
	if (client_sock_ != kInvalidSock) {
		close_socket_handle(client_sock_);
		client_sock_ = kInvalidSock;
	}
	recv_buf_.clear();
	breakpoints_.clear();
	autorun_done_ = false;
	autorun_path_.clear();
}

void MC6809GdbStub::close_listen() {
	if (listen_sock_ != kInvalidSock) {
		close_socket_handle(listen_sock_);
		listen_sock_ = kInvalidSock;
	}
}

bool MC6809GdbStub::accept_client_nonblocking() {
	if (listen_sock_ == kInvalidSock) return false;
	if (client_sock_ != kInvalidSock) return true;

	sockaddr_in cli_addr;
#ifdef _WIN32
	int addr_len = sizeof(cli_addr);
#else
	socklen_t addr_len = sizeof(cli_addr);
#endif
	native_sock_t s = accept(to_native(listen_sock_), reinterpret_cast<sockaddr*>(&cli_addr), &addr_len);
	if (s == INVALID_SOCKET) {
		return false;
	}

	client_sock_ = from_native(s);
	set_nodelay(client_sock_);
	set_nonblocking(client_sock_);
	recv_buf_.clear();
	breakpoints_.clear();
	autorun_done_ = false;
	state_ = STATE_STOPPED;
	pending_stop_reply_ = true;
	last_signal_ = 0x05;
	return true;
}

void MC6809GdbStub::poll_socket_nonblocking() {
	if (!enabled_) return;
	if (client_sock_ == kInvalidSock) {
		accept_client_nonblocking();
	}
	if (client_sock_ == kInvalidSock) return;

	native_sock_t cs = to_native(client_sock_);
	char buf[1024];
	for (;;) {
#ifdef _WIN32
		int n = recv(cs, buf, sizeof(buf), 0);
#else
		ssize_t n = recv(cs, buf, sizeof(buf), 0);
#endif
		if (n > 0) {
			recv_buf_.append(buf, static_cast<size_t>(n));
			process_stream();
		} else if (n == 0) {
			close_client();
			state_ = STATE_RUNNING;
			break;
		} else {
			int err = last_sock_err();
			if (!is_would_block(err)) {
				close_client();
				state_ = STATE_RUNNING;
			}
			break;
		}
	}
}

void MC6809GdbStub::service_stopped_loop() {
	while (enabled_ && client_sock_ != kInvalidSock && state_ == STATE_STOPPED) {
		if (pending_stop_reply_) {
			send_stop_reply(last_signal_);
			pending_stop_reply_ = false;
		}
		poll_socket_nonblocking();
		if (cpu_ && cpu_->emu) {
			cpu_->emu->process_waiting_in_debugger();
		}
		sleep_ms(5);
	}
}

bool MC6809GdbStub::before_instruction(uint16_t current_pc) {
	if (!enabled_ || !cpu_) return true;

	poll_socket_nonblocking();

	if (client_sock_ == kInvalidSock) {
		return true;
	}

	if (state_ == STATE_RUNNING && breakpoints_.find(current_pc) != breakpoints_.end()) {
		state_ = STATE_STOPPED;
		pending_stop_reply_ = true;
		last_signal_ = 0x05;
	}

	if (state_ == STATE_STOPPED) {
		service_stopped_loop();
	}

	return (client_sock_ == kInvalidSock) || (state_ != STATE_STOPPED);
}

void MC6809GdbStub::after_instruction(uint16_t /*executed_pc*/) {
	if (!enabled_ || client_sock_ == kInvalidSock) return;

	if (state_ == STATE_STEPPING) {
		state_ = STATE_STOPPED;
		pending_stop_reply_ = true;
		last_signal_ = 0x05;
		service_stopped_loop();
	}
}

void MC6809GdbStub::send_raw(const std::string& data) {
	if (client_sock_ == kInvalidSock || data.empty()) return;
	native_sock_t cs = to_native(client_sock_);
	size_t total = 0;
	while (total < data.size()) {
#ifdef _WIN32
		int sent = send(cs, data.data() + total, static_cast<int>(data.size() - total), 0);
#else
		ssize_t sent = send(cs, data.data() + total, data.size() - total, 0);
#endif
		if (sent <= 0) {
			int err = last_sock_err();
			if (is_would_block(err)) {
				sleep_ms(1);
				continue;
			}
			close_client();
			state_ = STATE_RUNNING;
			break;
		}
		total += static_cast<size_t>(sent);
	}
}

void MC6809GdbStub::send_packet(const std::string& payload) {
	uint8_t sum = 0;
	for (size_t i = 0; i < payload.size(); ++i) {
		sum = static_cast<uint8_t>(sum + static_cast<uint8_t>(payload[i]));
	}
	char tail[4];
	std::snprintf(tail, sizeof(tail), "#%02x", static_cast<unsigned int>(sum));
	std::string frame;
	frame.reserve(payload.size() + 4);
	frame.push_back('$');
	frame.append(payload);
	frame.append(tail, 3);
	send_raw(frame);
}

void MC6809GdbStub::send_stop_reply(uint8_t sig) {
	char buf[8];
	std::snprintf(buf, sizeof(buf), "S%02x", static_cast<unsigned int>(sig));
	send_packet(buf);
}

void MC6809GdbStub::process_stream() {
	size_t idx = 0;
	while (idx < recv_buf_.size()) {
		char ch = recv_buf_[idx];
		if (ch == '+') {
			++idx;
			continue;
		}
		if (ch == '\x03') {
			++idx;
			if (state_ == STATE_RUNNING) {
				state_ = STATE_STOPPED;
				pending_stop_reply_ = true;
				last_signal_ = 0x02;
			}
			continue;
		}
		if (ch == '$') {
			size_t hash_pos = recv_buf_.find('#', idx + 1);
			if (hash_pos == std::string::npos) {
				break;
			}
			if (hash_pos + 2 >= recv_buf_.size()) {
				break;
			}
			std::string payload = recv_buf_.substr(idx + 1, hash_pos - (idx + 1));
			send_raw("+");
			idx = hash_pos + 3;
			handle_packet(payload);
			continue;
		}
		++idx;
	}
	if (idx > 0) {
		recv_buf_.erase(0, idx);
	}
}

// 16進文字列を通常文字列へデコードするヘルパ
static std::string hex_to_ascii(const std::string& hex) {
	std::string out;
	out.reserve(hex.size() / 2);
	for (size_t i = 0; i + 1 < hex.size(); i += 2) {
		char buf[3] = { hex[i], hex[i + 1], '\0' };
		out.push_back(static_cast<char>(std::strtol(buf, nullptr, 16)));
	}
	return out;
}

static const char* kMc6809TargetXml =
"<?xml version=\"1.0\"?>\n"
"<!DOCTYPE target SYSTEM \"gdb-target.dtd\">\n"
"<target version=\"1.0\">\n"
"  <architecture>m6809</architecture>\n"
"  <feature name=\"org.gnu.gdb.m6809.core\">\n"
"    <reg name=\"cc\" bitsize=\"8\" type=\"uint8\" regnum=\"0\"/>\n"
"    <reg name=\"a\"  bitsize=\"8\" type=\"uint8\" regnum=\"1\"/>\n"
"    <reg name=\"b\"  bitsize=\"8\" type=\"uint8\" regnum=\"2\"/>\n"
"    <reg name=\"dp\" bitsize=\"8\" type=\"uint8\" regnum=\"3\"/>\n"
"    <reg name=\"x\"  bitsize=\"16\" type=\"uint16\" regnum=\"4\"/>\n"
"    <reg name=\"y\"  bitsize=\"16\" type=\"uint16\" regnum=\"5\"/>\n"
"    <reg name=\"u\"  bitsize=\"16\" type=\"uint16\" regnum=\"6\"/>\n"
"    <reg name=\"s\"  bitsize=\"16\" type=\"uint16\" regnum=\"7\"/>\n"
"    <reg name=\"pc\" bitsize=\"16\" type=\"code_ptr\" regnum=\"8\"/>\n"
"  </feature>\n"
"</target>\n";

void MC6809GdbStub::handle_packet(const std::string& pkt) {
#ifdef _WIN32
	OutputDebugStringA(("[GDB RX] " + pkt + "\n").c_str());
#endif
	if (pkt == "?") {
		pending_stop_reply_ = false;
		send_stop_reply(last_signal_);
		return;
	}
	if (pkt.compare(0, 10, "qSupported") == 0) {
#if GDB_ARCH_M6809_NATIVE
		send_packet("PacketSize=400;qXfer:features:read+");
#else
		send_packet("PacketSize=400");
#endif
		return;
	}
#if GDB_ARCH_M6809_NATIVE
	if (pkt.compare(0, 31, "qXfer:features:read:target.xml:") == 0) {
		size_t comma = pkt.find(',', 31);
		uint32_t offset = 0;
		uint32_t length = 0;
		if (comma != std::string::npos &&
			parse_hex_u32(pkt.data() + 31, comma - 31, offset) &&
			parse_hex_u32(pkt.data() + comma + 1, pkt.size() - (comma + 1), length)) {
			const size_t xml_len = std::strlen(kMc6809TargetXml);
			if (offset >= xml_len) {
				send_packet("l");
			}
			else {
				size_t avail = xml_len - static_cast<size_t>(offset);
				size_t chunk = (length < avail) ? static_cast<size_t>(length) : avail;
				std::string resp;
				resp.push_back((offset + chunk >= xml_len) ? 'l' : 'm');
				resp.append(kMc6809TargetXml + offset, chunk);
				send_packet(resp);
			}
		}
		else {
			send_packet("E01");
		}
		return;
	}
#endif
	if (pkt == "g") {
		send_packet(build_registers_hex());
		return;
	}
	if (!pkt.empty() && pkt[0] == 'G') {
		if (write_registers_hex(pkt.substr(1))) {
			send_packet("OK");
		} else {
			send_packet("E01");
		}
		return;
	}
	if (!pkt.empty() && pkt[0] == 'm') {
		size_t comma = pkt.find(',', 1);
		if (comma == std::string::npos) {
			send_packet("E01");
			return;
		}
		uint32_t addr = 0;
		uint32_t len = 0;
		if (!parse_hex_u32(pkt.data() + 1, comma - 1, addr) ||
		    !parse_hex_u32(pkt.data() + comma + 1, pkt.size() - (comma + 1), len)) {
			send_packet("E01");
			return;
		}
		send_packet(read_memory_hex(addr, static_cast<size_t>(len)));
		return;
	}
	if (!pkt.empty() && pkt[0] == 'M') {
		size_t comma = pkt.find(',', 1);
		size_t colon = (comma == std::string::npos) ? std::string::npos : pkt.find(':', comma + 1);
		if (comma == std::string::npos || colon == std::string::npos) {
			send_packet("E01");
			return;
		}
		uint32_t addr = 0;
		uint32_t len = 0;
		if (!parse_hex_u32(pkt.data() + 1, comma - 1, addr) ||
		    !parse_hex_u32(pkt.data() + comma + 1, colon - (comma + 1), len)) {
			send_packet("E01");
			return;
		}
		if (write_memory_hex(addr, pkt.substr(colon + 1))) {
			send_packet("OK");
		} else {
			send_packet("E01");
		}
		return;
	}
	if (pkt.compare(0, 3, "Z0,") == 0) {
		size_t comma = pkt.find(',', 3);
		uint32_t addr = 0;
		size_t len = (comma == std::string::npos) ? (pkt.size() - 3) : (comma - 3);
		if (parse_hex_u32(pkt.data() + 3, len, addr)) {
			breakpoints_.insert(static_cast<uint16_t>(addr & 0xffff));
			send_packet("OK");
		} else {
			send_packet("E01");
		}
		return;
	}
	if (pkt.compare(0, 3, "z0,") == 0) {
		size_t comma = pkt.find(',', 3);
		uint32_t addr = 0;
		size_t len = (comma == std::string::npos) ? (pkt.size() - 3) : (comma - 3);
		if (parse_hex_u32(pkt.data() + 3, len, addr)) {
			breakpoints_.erase(static_cast<uint16_t>(addr & 0xffff));
			send_packet("OK");
		} else {
			send_packet("E01");
		}
		return;
	}
	if (pkt == "vCont?") {
		send_packet("vCont;c;C;s;S");
		return;
	}
	if (pkt == "s" || pkt == "S" || pkt.compare(0, 7, "vCont;s") == 0 || pkt.compare(0, 7, "vCont;S") == 0) {
		state_ = STATE_STEPPING;
		pending_stop_reply_ = false;
		return;
	}
	if (!pkt.empty() && (pkt[0] == 'c' || pkt[0] == 'C' || pkt.compare(0, 7, "vCont;c") == 0 || pkt.compare(0, 7, "vCont;C") == 0)) {
		if (!autorun_done_) {
			autorun_done_ = true;
			if (!autorun_path_.empty()) {
				FILE* fp = std::fopen(autorun_path_.c_str(), "r");
				if (fp) {
					char d77_path[512] = { 0 };
					char basic_cmd[256] = { 0 };
					if (std::fgets(d77_path, sizeof(d77_path), fp)) {
						size_t len = std::strlen(d77_path);
						while (len > 0 && (d77_path[len - 1] == '\n' || d77_path[len - 1] == '\r')) {
							d77_path[--len] = '\0';
						}
					}
					if (std::fgets(basic_cmd, sizeof(basic_cmd), fp)) {
						size_t len = std::strlen(basic_cmd);
						while (len > 0 && (basic_cmd[len - 1] == '\n' || basic_cmd[len - 1] == '\r')) {
							basic_cmd[--len] = '\0';
						}
					}
					std::fclose(fp);
					VM* vm = static_cast<VM*>(cpu_->vm);
					if (vm && d77_path[0] != '\0') {
						std::string full_d77 = d77_path;
						if (full_d77.find(':') == std::string::npos && full_d77.at(0) != '/' && full_d77.at(0) != '\\') {
							size_t slash = autorun_path_.find_last_of("/\\");
							if (slash != std::string::npos) {
								full_d77 = autorun_path_.substr(0, slash + 1) + full_d77;
							}
						}
						vm->gdb_mount_and_run(full_d77.c_str(), basic_cmd);
					}
				}
			}
		}
		state_ = STATE_RUNNING;
		pending_stop_reply_ = false;
		return;
	}
	if (!pkt.empty() && (pkt[0] == 'D' || pkt[0] == 'k')) {
		send_packet("OK");
		close_client();
		state_ = STATE_RUNNING;
		return;
	}

	if (pkt.compare(0, 6, "qRcmd,") == 0) {
		std::string cmd = hex_to_ascii(pkt.substr(6));
		while (!cmd.empty() && (cmd.back() == '\r' || cmd.back() == '\n' || cmd.back() == ' ')) {
			cmd.pop_back();
		}
		if (cmd.compare(0, 8, "autorun ") == 0) {
			std::string p = cmd.substr(8);
			while (!p.empty() && (p.front() == '\'' || p.front() == '"' || p.front() == ' ')) {
				p.erase(0, 1);
			}
			while (!p.empty() && (p.back() == '\'' || p.back() == '"' || p.back() == ' ')) {
				p.pop_back();
			}
			for (size_t i = 0; i < p.size(); ++i) {
				if (p[i] == '\\') {
					p[i] = '/';
				}
			}
			autorun_path_ = p;
			autorun_done_ = false;
			send_packet("OK");
		}

		return;
	}

	send_packet("");
}

std::string MC6809GdbStub::build_registers_hex() const {
	if (!cpu_) {
		return std::string(180 * 2, '0');
	}

#if GDB_ARCH_M6809_NATIVE
	uint8_t raw[14];
	std::memset(raw, 0, sizeof(raw));
	raw[0] = cpu_->cc;
	raw[1] = cpu_->acc.b.h;
	raw[2] = cpu_->acc.b.l;
	raw[3] = cpu_->dp.b.h;
	raw[4] = static_cast<uint8_t>((cpu_->x.w.l >> 8) & 0xff);
	raw[5] = static_cast<uint8_t>(cpu_->x.w.l & 0xff);
	raw[6] = static_cast<uint8_t>((cpu_->y.w.l >> 8) & 0xff);
	raw[7] = static_cast<uint8_t>(cpu_->y.w.l & 0xff);
	raw[8] = static_cast<uint8_t>((cpu_->u.w.l >> 8) & 0xff);
	raw[9] = static_cast<uint8_t>(cpu_->u.w.l & 0xff);
	raw[10] = static_cast<uint8_t>((cpu_->s.w.l >> 8) & 0xff);
	raw[11] = static_cast<uint8_t>(cpu_->s.w.l & 0xff);
	raw[12] = static_cast<uint8_t>((cpu_->pc.w.l >> 8) & 0xff);
	raw[13] = static_cast<uint8_t>(cpu_->pc.w.l & 0xff);
	return to_hex_bytes(raw, sizeof(raw));
#else
	const uint32_t reg_a  = static_cast<uint32_t>(cpu_->acc.b.h);
	const uint32_t reg_b  = static_cast<uint32_t>(cpu_->acc.b.l);
	const uint32_t reg_d  = static_cast<uint32_t>(cpu_->acc.w.l & 0xffff);
	const uint32_t reg_dp = static_cast<uint32_t>(cpu_->dp.b.h);
	const uint32_t reg_cc = static_cast<uint32_t>(cpu_->cc);
	const uint32_t reg_x  = static_cast<uint32_t>(cpu_->x.w.l & 0xffff);
	const uint32_t reg_y  = static_cast<uint32_t>(cpu_->y.w.l & 0xffff);
	const uint32_t reg_u  = static_cast<uint32_t>(cpu_->u.w.l & 0xffff);
	const uint32_t reg_s  = static_cast<uint32_t>(cpu_->s.w.l & 0xffff);
	const uint32_t reg_pc = static_cast<uint32_t>(cpu_->pc.w.l & 0xffff);

	std::string bytes;
	bytes.reserve(180);

	append_be32(bytes, reg_a);   // d0 = A
	append_be32(bytes, reg_b);   // d1 = B
	append_be32(bytes, reg_dp);  // d2 = DP
	append_be32(bytes, reg_cc);  // d3 = CC
	append_be32(bytes, reg_d);   // d4 = D (16bit A:B)
	for (int i = 0; i < 3; ++i) append_be32(bytes, 0); // d5..d7 = 0
	append_be32(bytes, reg_x);
	append_be32(bytes, reg_y);
	append_be32(bytes, reg_u);
	for (int i = 0; i < 4; ++i) append_be32(bytes, 0);
	append_be32(bytes, reg_s);
	append_be32(bytes, reg_cc);
	append_be32(bytes, reg_pc);

	bytes.append(108, '\0');
	return to_hex_bytes(reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size());
#endif
}

bool MC6809GdbStub::write_registers_hex(const std::string& hex) {
	if (!cpu_) return false;
#if !GDB_ARCH_M6809_NATIVE
	if (hex.size() < 72 * 2) return false;
	cpu_->acc.b.h = static_cast<uint8_t>(read_be32_hex(hex, 0) & 0xff);
	cpu_->acc.b.l = static_cast<uint8_t>(read_be32_hex(hex, 4) & 0xff);
	cpu_->dp.b.h  = static_cast<uint8_t>(read_be32_hex(hex, 8) & 0xff);
	cpu_->cc      = static_cast<uint8_t>(read_be32_hex(hex, 12) & 0xff);
	cpu_->x.w.l   = static_cast<uint16_t>(read_be32_hex(hex, 32) & 0xffff);
	cpu_->y.w.l   = static_cast<uint16_t>(read_be32_hex(hex, 36) & 0xffff);
	cpu_->u.w.l   = static_cast<uint16_t>(read_be32_hex(hex, 40) & 0xffff);
	cpu_->s.w.l   = static_cast<uint16_t>(read_be32_hex(hex, 60) & 0xffff);
	cpu_->pc.w.l  = static_cast<uint16_t>(read_be32_hex(hex, 68) & 0xffff);
	return true;
#else
	if (hex.size() < 14 * 2) return false;
	auto read_u8 = [&](size_t idx) -> uint8_t {
		return static_cast<uint8_t>((hex_val(hex[idx * 2]) << 4) | hex_val(hex[idx * 2 + 1]));
};
	auto read_u16 = [&](size_t idx) -> uint16_t {
		return static_cast<uint16_t>((static_cast<uint16_t>(read_u8(idx)) << 8) | read_u8(idx + 1));
	};
	cpu_->cc = read_u8(0);
	cpu_->acc.b.h = read_u8(1);
	cpu_->acc.b.l = read_u8(2);
	cpu_->dp.b.h = read_u8(3);
	cpu_->x.w.l = read_u16(4);
	cpu_->y.w.l = read_u16(6);
	cpu_->u.w.l = read_u16(8);
	cpu_->s.w.l = read_u16(10);
	cpu_->pc.w.l = read_u16(12);
	return true;
#endif
}

std::string MC6809GdbStub::read_memory_hex(uint32_t addr, size_t len) {
	if (!cpu_ || len == 0) return std::string();
	if (len > 4096) len = 4096;

	DEVICE* mem = (cpu_->__USE_DEBUGGER && cpu_->d_mem_stored) ? cpu_->d_mem_stored : cpu_->d_mem;
	if (!mem) return std::string();

#if !GDB_ARCH_M6809_NATIVE
	// m68k 偽装時: GDB がステップオーバー (F10) でスタックトップの戻り番地 (4バイト) を読む際、
	// MC6809 の 2バイト戻り番地を 32ビットビッグエンディアン (0x0000XXXX) に拡張して返す
	const uint32_t reg_s = static_cast<uint32_t>(cpu_->s.w.l & 0xffff);
	if (len == 4 && (addr & 0xffff) == reg_s) {
		uint8_t hi = static_cast<uint8_t>(mem->read_data8(reg_s) & 0xff);
		uint8_t lo = static_cast<uint8_t>(mem->read_data8((reg_s + 1) & 0xffff) & 0xff);
		char b[9];
		std::snprintf(b, sizeof(b), "0000%02x%02x", static_cast<unsigned int>(hi), static_cast<unsigned int>(lo));
		return std::string(b, 8);
	}
#endif

	std::string out;
	out.reserve(len * 2);
	for (size_t i = 0; i < len; ++i) {
		uint32_t a = (addr + static_cast<uint32_t>(i)) & 0xffff;
		uint8_t val = static_cast<uint8_t>(mem->read_data8(a) & 0xff);
		char b[3];
		std::snprintf(b, sizeof(b), "%02x", static_cast<unsigned int>(val));
		out.append(b, 2);
	}
	return out;
}

bool MC6809GdbStub::write_memory_hex(uint32_t addr, const std::string& hex) {
	if (!cpu_) return false;
	if (hex.size() % 2 != 0) return false;

	DEVICE* mem = (cpu_->__USE_DEBUGGER && cpu_->d_mem_stored) ? cpu_->d_mem_stored : cpu_->d_mem;
	if (!mem) return false;
	size_t nbytes = hex.size() / 2;
	for (size_t i = 0; i < nbytes; ++i) {
		uint8_t hi = hex_val(hex[i * 2]);
		uint8_t lo = hex_val(hex[i * 2 + 1]);
		if (hi > 15 || lo > 15) return false;
		uint8_t val = static_cast<uint8_t>((hi << 4) | lo);
		uint32_t a = (addr + static_cast<uint32_t>(i)) & 0xffff;
		mem->write_data8(a, val);
	}
	return true;
}

uint8_t MC6809GdbStub::hex_val(char c) {
	if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
	if (c >= 'a' && c <= 'f') return static_cast<uint8_t>(10 + (c - 'a'));
	if (c >= 'A' && c <= 'F') return static_cast<uint8_t>(10 + (c - 'A'));
	return 0xff;
}

bool MC6809GdbStub::parse_hex_u32(const char* p, size_t len, uint32_t& out) {
	if (!p || len == 0) return false;
	uint32_t v = 0;
	for (size_t i = 0; i < len; ++i) {
		uint8_t hv = hex_val(p[i]);
		if (hv > 15) return false;
		v = (v << 4) | hv;
	}
	out = v;
	return true;
}

std::string MC6809GdbStub::to_hex_bytes(const uint8_t* data, size_t len) {
	static const char kHex[] = "0123456789abcdef";
	std::string out;
	out.resize(len * 2);
	for (size_t i = 0; i < len; ++i) {
		out[i * 2]     = kHex[(data[i] >> 4) & 0x0f];
		out[i * 2 + 1] = kHex[data[i] & 0x0f];
	}
	return out;
}

void MC6809GdbStub::append_be32(std::string& out, uint32_t val) {
	out.push_back(static_cast<char>((val >> 24) & 0xff));
	out.push_back(static_cast<char>((val >> 16) & 0xff));
	out.push_back(static_cast<char>((val >> 8) & 0xff));
	out.push_back(static_cast<char>(val & 0xff));
}

uint32_t MC6809GdbStub::read_be32_hex(const std::string& hex, size_t byte_index) {
	uint32_t v = 0;
	for (size_t i = 0; i < 4; ++i) {
		uint8_t hi = hex_val(hex[(byte_index + i) * 2]);
		uint8_t lo = hex_val(hex[(byte_index + i) * 2 + 1]);
		uint8_t b = static_cast<uint8_t>(((hi > 15 ? 0 : hi) << 4) | (lo > 15 ? 0 : lo));
		v = (v << 8) | b;
	}
	return v;
}
