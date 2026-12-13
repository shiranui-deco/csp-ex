
/*
 * FM不死鳥計画 NEOCREATEシリーズ拡張カードNo.2
 * 増設サブシステムカードNEO : Additional Sub System Card V99x8 NEO(ASV99x8 NEO) [fm7_asv99x8neo.h]
 * 元ネタはOh!FM1989/08の「増設サブシステムカード」です。
 * それをベースに現代化しV9958/V9968+Geo3Dに対応したカードです。
 */

#ifndef FM7_ASV99X8NEO_H_
#define FM7_ASV99X8NEO_H_

#include "../device.h"

class v99x8_device;

enum {
	ASV_CHIP_NONE = 0,
	ASV_CHIP_V9938 = 1,
	ASV99X8NEO_CHIP_V9938 = 2,
	ASV99X8NEO_CHIP_V9958 = 3,
	// 将来拡張用:
	// ASV99X8NEO_CHIP_V9968 = 4,
};

#define SIG_ASV99X8NEO_VDP_IRQ  0

class ASV99X8NEO : public DEVICE
{
private:
	v99x8_device* vdp;
	outputs_t outputs_irq;
	int chip_type;

public:
	ASV99X8NEO(VM_TEMPLATE* parent_vm, EMU* parent_emu);
	virtual ~ASV99X8NEO() {};

	// CSP 標準インターフェース
	void initialize();
	void reset();
	void update_config();
	void write_io8(uint32_t addr, uint32_t data);
	uint32_t read_io8(uint32_t addr);
	void write_signal(int id, uint32_t data, uint32_t mask);
	void draw_screen();
	bool process_state(FILEIO* state_fio, bool loading);

	const _TCHAR* get_device_name()
	{
		return _T("ASV99x8 NEO Card");
	}

	// 配線・設定用インターフェース（fm7.cpp の呼び出しに完全一致）
	void set_chip_type(int type);
	int get_chip_type() const { return chip_type; }

	void set_context_intr(DEVICE* device, int id, uint32_t mask = 0xffffffff)
	{
		register_output_signal(&outputs_irq, device, id, mask);
	}
};

#endif // FM7_ASV99X8NEO_H_
