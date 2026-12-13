/*
 * 増設サブシステムカードNEO : Additional Sub System Card V99x8 NEO(ASV99x8 NEO) [fm7_asv99x8neo.cpp]
 */

#include "../v9938.h"
#include "fm7_asv99x8neo.h"

// 開発用デフォルト（フェーズCで config へ移行）
#define DEFAULT_ASV99X8NEO_CHIP  ASV99X8NEO_CHIP_V9958

ASV99X8NEO::ASV99X8NEO(VM_TEMPLATE* parent_vm, EMU* parent_emu) : DEVICE(parent_vm, parent_emu)
{
	vdp = NULL;
	chip_type = -1;
	initialize_output_signals(&outputs_irq);
	set_device_name(_T("ASV99x8 NEO Card"));

	// VDPインスタンスは1つだけ生成（省メモリ・EVENT登録も1回のみ）
	vdp = new v9958_device(vm, emu);
	vdp->set_vram_size(VDP_MEMODY_SIZE);
	vdp->set_context_irq(this, SIG_ASV99X8NEO_VDP_IRQ, 0xffffffff);

	set_chip_type(config.asv99x8neo_chip_type);
}

void ASV99X8NEO::set_chip_type(int type)
{
	if (chip_type == type) {
		return;
	}
	chip_type = type;

	if (vdp != NULL && chip_type != ASV_CHIP_NONE) {
		switch (chip_type) {
		case ASV99X8NEO_CHIP_V9938:
		case ASV_CHIP_V9938:
			vdp->set_model(MODEL_V9938);
			break;
		case ASV99X8NEO_CHIP_V9958:
		default:
			vdp->set_model(MODEL_V9958);
			break;
		}
		vdp->reset();
	}
	write_signals(&outputs_irq, 0);
}

void ASV99X8NEO::update_config()
{
	if (chip_type != config.asv99x8neo_chip_type) {
		set_chip_type(config.asv99x8neo_chip_type);
	}
}

void ASV99X8NEO::initialize()
{
}

void ASV99X8NEO::reset()
{
	write_signals(&outputs_irq, 0);
}

void ASV99X8NEO::write_io8(uint32_t addr, uint32_t data)
{
	if(vdp != NULL) {
		vdp->write_io8(addr & 3, data);
	}
}

uint32_t ASV99X8NEO::read_io8(uint32_t addr)
{
	if(vdp != NULL) {
		return vdp->read_io8(addr & 3);
	}
	return 0xff;
}

void ASV99X8NEO::write_signal(int id, uint32_t data, uint32_t mask)
{
	if(id == SIG_ASV99X8NEO_VDP_IRQ) {
		write_signals(&outputs_irq, (data & mask) ? 0xffffffff : 0);
	}
}

void ASV99X8NEO::draw_screen()
{
	if(vdp != NULL) {
		vdp->draw_screen();
	}
}

#define STATE_VERSION 1

bool ASV99X8NEO::process_state(FILEIO* state_fio, bool loading)
{
	if(!state_fio->StateCheckUint32(STATE_VERSION)) {
		return false;
	}
	if(!state_fio->StateCheckInt32(this_device_id)) {
		return false;
	}
	state_fio->StateValue(chip_type);
	return true;
}
