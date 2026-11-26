
/*
	Skelton for retropc emulator

	Author : shiranui.deco
	Date   : 2026.11.26 -

	[ gdb stub header ]
*/

#ifndef _MC6809_GDB_STUB_H_
#define _MC6809_GDB_STUB_H_

#include <cstdint>
#include <cstddef>
#include <set>
#include <string>

#ifndef GDB_ARCH_M6809_NATIVE
#define GDB_ARCH_M6809_NATIVE 1
#endif

class MC6809;

class MC6809GdbStub {
public:
	static constexpr uint16_t DEFAULT_PORT = 1234;

	explicit MC6809GdbStub(MC6809* cpu, uint16_t port = DEFAULT_PORT);
	~MC6809GdbStub();

	bool start();
	void stop();
	bool is_enabled() const { return enabled_; }

	bool before_instruction(uint16_t current_pc);
	void after_instruction(uint16_t executed_pc);
	void poll_socket_nonblocking();

private:
	enum RunState {
		STATE_STOPPED = 0,
		STATE_STEPPING,
		STATE_RUNNING
	};

	using socket_handle_t = uintptr_t;

	MC6809* cpu_;
	uint16_t port_;
	bool enabled_;
	bool wsa_initialized_;

	socket_handle_t listen_sock_;
	socket_handle_t client_sock_;
	std::string recv_buf_;

	RunState state_;
	bool pending_stop_reply_;
	uint8_t last_signal_;
	std::set<uint16_t> breakpoints_;

	bool autorun_done_;
	std::string autorun_path_;

	void close_client();
	void close_listen();
	bool accept_client_nonblocking();
	void service_stopped_loop();

	void process_stream();
	void handle_packet(const std::string& pkt);
	void send_raw(const std::string& data);
	void send_packet(const std::string& payload);
	void send_stop_reply(uint8_t sig = 0x05);

	std::string build_registers_hex() const;
	bool write_registers_hex(const std::string& hex);
	std::string read_memory_hex(uint32_t addr, size_t len);
	bool write_memory_hex(uint32_t addr, const std::string& hex);

	static uint8_t hex_val(char c);
	static bool parse_hex_u32(const char* p, size_t len, uint32_t& out);
	static std::string to_hex_bytes(const uint8_t* data, size_t len);
	static void append_be32(std::string& out, uint32_t val);
	static uint32_t read_be32_hex(const std::string& hex, size_t byte_index);
};

#endif // _MC6809_GDB_STUB_H_
