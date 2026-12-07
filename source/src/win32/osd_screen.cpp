/*
	Skelton for retropc emulator

	Author : Takeda.Toshiya
	Date   : 2015.11.20-

	[ win32 screen ]
*/

#include "osd.h"

#ifdef _UNITY
#include "..\winplugin\emuwrap.h"
extern emuwrap g_emucore;
#endif

#define REC_VIDEO_SUCCESS	1
#define REC_VIDEO_FULL		2
#define REC_VIDEO_ERROR		3

// Step 3 テスト用切り替えマクロ（0:FM-7のみ, 1:VDPのみ, 2:画面合成, 3:デュアル並列）
#define VDP_DISP_MODE_DUAL		0
#define VDP_DISP_MODE_FM7		1
#define VDP_DISP_MODE_VDP		2
#define VDP_DISP_MODE_COMP_FM7	3  // VDPが下、FM-7が上（デフォルト）
#define VDP_DISP_MODE_COMP_VDP  4  // VDPが上、FM-7が下

#define VDP_DISP_MODE VDP_DISP_MODE_DUAL

// サブウィンドウの配置位置（0:右[デフォルト], 1:左, 2:上, 3:下）
#define VDP_SUB_POS_RIGHT   0
#define VDP_SUB_POS_LEFT    1
#define VDP_SUB_POS_TOP     2
#define VDP_SUB_POS_BOTTOM  3

#define VDP_SUB_POS         VDP_SUB_POS_RIGHT

#ifdef USE_AVSV99X8NEO
static LRESULT CALLBACK SubWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message) {
	case WM_CLOSE:
		ShowWindow(hWnd, SW_HIDE);
		config.asv99x8neo_disp_mode = VDP_DISP_MODE_FM7;
		return 0;
	case WM_ERASEBKGND:
		return 1; // ちらつき防止
	}
	return DefWindowProc(hWnd, message, wParam, lParam);
}

static void update_sub_vdp_window_pos(HWND hSub, HWND hParent, int pos_mode, const RECT* parent_rect = NULL)
{
	if (hSub == NULL || hParent == NULL) return;

	RECT rcParent, rcSub;
	if (parent_rect != NULL) {
		rcParent = *parent_rect;
	}
	else if (!GetWindowRect(hParent, &rcParent)) {
		return;
	}
	if (!GetWindowRect(hSub, &rcSub)) return;

	int sub_w = rcSub.right - rcSub.left;
	int sub_h = rcSub.bottom - rcSub.top;
	int pos_x = rcParent.left;
	int pos_y = rcParent.top;

	switch (pos_mode) {
	case VDP_SUB_POS_LEFT:   // 左側
		pos_x = rcParent.left - sub_w;
		pos_y = rcParent.top;
		break;
	case VDP_SUB_POS_TOP:    // 上側
		pos_x = rcParent.left;
		pos_y = rcParent.top - sub_h;
		break;
	case VDP_SUB_POS_BOTTOM: // 下側
		pos_x = rcParent.left;
		pos_y = rcParent.bottom;
		break;
	case VDP_SUB_POS_RIGHT:  // 右側（デフォルト）
	default:
		pos_x = rcParent.right;
		pos_y = rcParent.top;
		break;
	}

	// 画面外（マルチモニターの仮想スクリーン領域外）にはみ出さないよう補正
	int min_x = GetSystemMetrics(SM_XVIRTUALSCREEN);
	int min_y = GetSystemMetrics(SM_YVIRTUALSCREEN);
	int max_x = min_x + GetSystemMetrics(SM_CXVIRTUALSCREEN);
	int max_y = min_y + GetSystemMetrics(SM_CYVIRTUALSCREEN);

	if (pos_x < min_x) pos_x = min_x;
	if (pos_y < min_y) pos_y = min_y;
	if (pos_x + sub_w > max_x) pos_x = max_x - sub_w;
	if (pos_y + sub_h > max_y) pos_y = max_y - sub_h;

	SetWindowPos(hSub, NULL, pos_x, pos_y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

#define SUB_WINDOWS_CLASS_NAME "Addition Sub System Display"
static HWND create_sub_vdp_window(HINSTANCE hInstance, HWND hParent, int pos_mode)
{
	WNDCLASS wc = { 0 };
	wc.lpfnWndProc = SubWndProc;
	wc.hInstance = hInstance;
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
	wc.lpszClassName = _T(SUB_WINDOWS_CLASS_NAME);
	RegisterClass(&wc);

	RECT rc = { 0, 0, SUB_SCREEN_WIDTH, SUB_SCREEN_HEIGHT };
	DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	AdjustWindowRect(&rc, style, FALSE);

	HWND hSub = CreateWindow(
		_T(SUB_WINDOWS_CLASS_NAME),
		_T(SUB_WINDOWS_CLASS_NAME),
		style,
		CW_USEDEFAULT, CW_USEDEFAULT,
		rc.right - rc.left, rc.bottom - rc.top,
		NULL, NULL, hInstance, NULL
	);

	update_sub_vdp_window_pos(hSub, hParent, pos_mode);
	return hSub;
}

#endif

void OSD::initialize_screen()
{
	host_window_width = WINDOW_WIDTH;
	host_window_height = WINDOW_HEIGHT;
	host_window_mode = true;
	
	vm_screen_width = SCREEN_WIDTH;
	vm_screen_height = SCREEN_HEIGHT;
#ifdef USE_AVSV99X8NEO
	vm_sub_screen_width = SUB_SCREEN_WIDTH;
	vm_sub_screen_height = SUB_SCREEN_HEIGHT;
#endif
	vm_window_width = WINDOW_WIDTH;
	vm_window_height = WINDOW_HEIGHT;
	vm_window_width_aspect = WINDOW_WIDTH_ASPECT;
	vm_window_height_aspect = WINDOW_HEIGHT_ASPECT;
	
	memset(&vm_screen_buffer, 0, sizeof(bitmap_t));
#ifdef USE_AVSV99X8NEO
	memset(&vm_sub_screen_buffer, 0, sizeof(bitmap_t));	// 増設サブシステムカードNEO(ASV99x8NEO)
	memset(&composed_screen_buffer, 0, sizeof(bitmap_t));
	memset(&sub_filtered_screen_buffer, 0, sizeof(bitmap_t));
	memset(&sub_rotated_screen_buffer, 0, sizeof(bitmap_t));
	memset(&sub_stretched_screen_buffer, 0, sizeof(bitmap_t));
	memset(&sub_shrinked_screen_buffer, 0, sizeof(bitmap_t));
	memset(&comp_fm_work_buffer, 0, sizeof(bitmap_t));
	sub_window_handle = NULL;
#endif
#ifdef USE_SCREEN_FILTER
	memset(&filtered_screen_buffer, 0, sizeof(bitmap_t));
	memset(&tmp_filtered_screen_buffer, 0, sizeof(bitmap_t));
#endif
//#ifdef USE_SCREEN_ROTATE
	memset(&rotated_screen_buffer, 0, sizeof(bitmap_t));
//#endif
	memset(&stretched_screen_buffer, 0, sizeof(bitmap_t));
	memset(&shrinked_screen_buffer, 0, sizeof(bitmap_t));
	memset(&reversed_screen_buffer, 0, sizeof(bitmap_t));
	memset(&video_screen_buffer, 0, sizeof(bitmap_t));
	memset(&video_sub_screen_buffer, 0, sizeof(bitmap_t));

#ifdef SUPPORT_D2D1
	pD2d1Factory = NULL;
	pD2d1DCRenderTarget = NULL;
	pD2d1HwndRenderTarget = NULL;
	pD2d1Bitmap = NULL;
#endif
#ifdef SUPPORT_D3D9
	lpd3d9 = NULL;
	lpd3d9Device = NULL;
	lpd3d9Surface = NULL;
	lpd3d9OffscreenSurface = NULL;
	d3d9_device_lost = false;
#endif
	now_record_video = false;
	pAVIStream = NULL;
	pAVICompressed = NULL;
	pAVIFile = NULL;
	
	first_draw_screen = false;
	first_invalidate = true;
	self_invalidate = false;

#ifdef USE_AVSV99X8NEO
	pAVISubStream = NULL;
	pAVISubCompressed = NULL;
	pAVISubFile = NULL;
	hVideoSubThread = (HANDLE)0;
#endif
}

void OSD::release_screen()
{
	stop_record_video();
	
#ifdef SUPPORT_D2D1
	release_d2d1();
#endif
#ifdef SUPPORT_D3D9
	release_d3d9();
#endif
	release_screen_buffer(&vm_screen_buffer);
#ifdef USE_AVSV99X8NEO
	release_screen_buffer(&vm_sub_screen_buffer);
	if (sub_window_handle != NULL) {
		DestroyWindow(sub_window_handle);
		sub_window_handle = NULL;
	}
	release_screen_buffer(&composed_screen_buffer);
	release_screen_buffer(&sub_filtered_screen_buffer);
	release_screen_buffer(&sub_rotated_screen_buffer);
	release_screen_buffer(&sub_stretched_screen_buffer);
	release_screen_buffer(&sub_shrinked_screen_buffer);
	release_screen_buffer(&comp_fm_work_buffer);
#endif
#ifdef USE_SCREEN_FILTER
	release_screen_buffer(&filtered_screen_buffer);
	release_screen_buffer(&tmp_filtered_screen_buffer);
#endif
//#ifdef USE_SCREEN_ROTATE
	release_screen_buffer(&rotated_screen_buffer);
//#endif
	release_screen_buffer(&stretched_screen_buffer);
	release_screen_buffer(&shrinked_screen_buffer);
	release_screen_buffer(&reversed_screen_buffer);
	release_screen_buffer(&video_screen_buffer);
	release_screen_buffer(&video_sub_screen_buffer);
}

double OSD::get_window_mode_power(int mode)
{
	if(mode + WINDOW_MODE_BASE == 2) {
		return 1.5;
	} else if(mode + WINDOW_MODE_BASE > 2) {
		return mode + WINDOW_MODE_BASE - 1;
	}
	return mode + WINDOW_MODE_BASE;
}

// ヘルパー関数（get_window_mode_width の直前に配置）
static void get_current_base_window_size(int* w, int* h, int* w_asp, int* h_asp, int def_w, int def_h, int def_w_asp, int def_h_asp)
{
	*w = def_w;
	*h = def_h;
	*w_asp = def_w_asp;
	*h_asp = def_h_asp;

#ifdef USE_AVSV99X8NEO
	int disp_mode = (config.asv99x8neo_chip_type != CONFIG_VDP_CHIP_NONE) ? config.asv99x8neo_disp_mode : VDP_DISP_MODE_FM7;
	if (disp_mode == VDP_DISP_MODE_VDP) {
		// VDPシングル: 1:1時は 512x424、4:3時は 640x480
		*w = SUB_SCREEN_WIDTH;
		*h = SUB_SCREEN_HEIGHT;
		*w_asp = 640;
		*h_asp = 480;
	}
	else if (disp_mode == VDP_DISP_MODE_COMP_FM7 || disp_mode == VDP_DISP_MODE_COMP_VDP) {
		// 画面合成: 1:1時は 640x424、4:3時は 640x480
		*w = max(def_w, SUB_SCREEN_WIDTH);
		*h = max(def_h, SUB_SCREEN_HEIGHT);
		*w_asp = 640;
		*h_asp = 480;
	}
#endif
}

int OSD::get_window_mode_width(int mode)
{
	int w, h, w_asp, h_asp;
	get_current_base_window_size(&w, &h, &w_asp, &h_asp, vm_window_width, vm_window_height, vm_window_width_aspect, vm_window_height_aspect);
	if (config.rotate_type == 1 || config.rotate_type == 3) {
		return (int)((config.window_stretch_type == 0 ? h : h_asp) * get_window_mode_power(mode));
	}
	return (int)((config.window_stretch_type == 0 ? w : w_asp) * get_window_mode_power(mode));
}

int OSD::get_window_mode_height(int mode)
{
	int w, h, w_asp, h_asp;
	get_current_base_window_size(&w, &h, &w_asp, &h_asp, vm_window_width, vm_window_height, vm_window_width_aspect, vm_window_height_aspect);
	if (config.rotate_type == 1 || config.rotate_type == 3) {
		return (int)((config.window_stretch_type == 0 ? w : w_asp) * get_window_mode_power(mode));
	}
	return (int)((config.window_stretch_type == 0 ? h : h_asp) * get_window_mode_power(mode));
}

void OSD::set_host_window_size(int window_width, int window_height, bool window_mode)
{
	if(window_width != -1) {
		host_window_width = window_width;
	}
	if(window_height != -1) {
		host_window_height = window_height;
	}
	host_window_mode = window_mode;
	
	first_draw_screen = false;
	first_invalidate = true;

#ifdef USE_AVSV99X8NEO
	if (host_window_mode) {
		update_sub_vdp_window_size();
	}
#endif
}

void OSD::set_vm_screen_size(int screen_width, int screen_height, int window_width, int window_height, int window_width_aspect, int window_height_aspect)
{
	if(vm_screen_width != screen_width || vm_screen_height != screen_height) {
		if(window_width == -1) {
			window_width = screen_width;
		}
		if(window_height == -1) {
			window_height = screen_height;
		}
		if(window_width_aspect == -1) {
			window_width_aspect = window_width;
		}
		if(window_height_aspect == -1) {
			window_height_aspect = window_height;
		}
		vm_screen_width = screen_width;
		vm_screen_height = screen_height;
		
		if(vm_window_width != window_width || vm_window_height != window_height || vm_window_width_aspect != window_width_aspect || vm_window_height_aspect != window_height_aspect) {
			vm_window_width = window_width;
			vm_window_height = window_height;
			vm_window_width_aspect = window_width_aspect;
			vm_window_height_aspect = window_height_aspect;
			
#ifndef _UNITY		// MARU
			// change the window size
			PostMessage(main_window_handle, WM_RESIZE, 0L, 0L);
#endif
		} else {
			// to make sure
			set_host_window_size(-1, -1, host_window_mode);
		}
	}
	if(vm_screen_buffer.width != vm_screen_width || vm_screen_buffer.height != vm_screen_height) {
		if(now_record_video) {
			stop_record_video();
//			stop_record_sound();
		}
		initialize_screen_buffer(&vm_screen_buffer, vm_screen_width, vm_screen_height, COLORONCOLOR);
	}
#ifdef USE_AVSV99X8NEO
	if (vm_sub_screen_buffer.width != vm_sub_screen_width || vm_sub_screen_buffer.height != vm_sub_screen_height) {
		if (now_record_video) {
			stop_record_video();
			//			stop_record_sound();
		}
		initialize_screen_buffer(&vm_sub_screen_buffer, vm_sub_screen_width, vm_sub_screen_height, COLORONCOLOR);
	}
#endif
}

void OSD::set_vm_screen_lines(int lines)
{
//	set_vm_screen_size(vm_screen_width, lines, vm_window_width, vm_window_height, vm_window_width_aspect, vm_screen_height);
}

scrntype_t* OSD::get_vm_screen_buffer(int y)
{
	return vm_screen_buffer.get_buffer(y);
}

#ifdef USE_AVSV99X8NEO
scrntype_t* OSD::get_vm_sub_screen_buffer(int y)
{
	return vm_sub_screen_buffer.get_buffer(y);
}
#endif

#ifdef USE_AVSV99X8NEO
void OSD::update_sub_vdp_window()
{
	if (sub_window_handle == NULL) {
		sub_window_handle = create_sub_vdp_window(instance_handle, main_window_handle, config.asv99x8neo_sub_pos);
		update_sub_vdp_window_size();
	}
	if (!IsWindowVisible(sub_window_handle)) {
		ShowWindow(sub_window_handle, SW_SHOWNOACTIVATE);
	}

	RECT rcClient;
	GetClientRect(sub_window_handle, &rcClient);
	int sub_w = rcClient.right - rcClient.left;
	int sub_h = rcClient.bottom - rcClient.top;
	if (sub_w <= 0 || sub_h <= 0 || !vm_sub_screen_buffer.initialized()) return;

	bool is_aspect_4_3 = (config.window_stretch_type != 0);
	bool is_rot90 = (config.rotate_type == 1 || config.rotate_type == 3);

	// 4:3 時は 640x480 枠の中央に 565.333x424 比率で配置、1:1 時はクライアント全体
	int draw_w = sub_w;
	int draw_h = sub_h;
	if (is_aspect_4_3) {
		if (is_rot90) {
			double scale = (double)sub_w / 480.0;
			draw_w = (int)round(424.0 * scale);
			draw_h = (int)round(565.333 * scale);
		}
		else {
			double scale = (double)sub_h / 480.0;
			draw_w = (int)round(565.333 * scale);
			draw_h = (int)round(424.0 * scale);
		}
	}
	int dest_x = (sub_w - draw_w) / 2;
	int dest_y = (sub_h - draw_h) / 2;

	int base_w = SUB_SCREEN_WIDTH;  // 512
	int base_h = SUB_SCREEN_HEIGHT; // 424
	int tmp_w = is_rot90 ? base_h : base_w;
	int tmp_h = is_rot90 ? base_w : base_h;

	int dest_pow_x = max(1, (int)ceil((double)draw_w / (double)tmp_w));
	int dest_pow_y = max(1, (int)ceil((double)draw_h / (double)tmp_h));
	int tmp_pow_x = is_rot90 ? dest_pow_y : dest_pow_x;
	int tmp_pow_y = is_rot90 ? dest_pow_x : dest_pow_y;

	bitmap_t* sub_draw_buf = &vm_sub_screen_buffer;

#ifdef USE_SCREEN_FILTER
	if (config.filter_type == SCREEN_FILTER_RGB) {
		// 4:3 モード時は非整数倍縮小による縦筋（モアレ）を防ぐため x1 フィルタを適用
		int f_pow_x = is_aspect_4_3 ? 1 : max(1, tmp_pow_x);
		int f_pow_y = is_aspect_4_3 ? 1 : max(1, tmp_pow_y);
		if (sub_filtered_screen_buffer.width != base_w * f_pow_x || sub_filtered_screen_buffer.height != base_h * f_pow_y) {
			initialize_screen_buffer(&sub_filtered_screen_buffer, base_w * f_pow_x, base_h * f_pow_y, COLORONCOLOR);
		}
		apply_rgb_filter_to_screen_buffer(sub_draw_buf, &sub_filtered_screen_buffer);
		sub_draw_buf = &sub_filtered_screen_buffer;
	}
#endif
	if (config.rotate_type != 0) {
		int rot_w = is_rot90 ? sub_draw_buf->height : sub_draw_buf->width;
		int rot_h = is_rot90 ? sub_draw_buf->width : sub_draw_buf->height;
		if (sub_rotated_screen_buffer.width != rot_w || sub_rotated_screen_buffer.height != rot_h) {
			initialize_screen_buffer(&sub_rotated_screen_buffer, rot_w, rot_h, COLORONCOLOR);
		}
		rotate_screen_buffer(sub_draw_buf, &sub_rotated_screen_buffer);
		sub_draw_buf = &sub_rotated_screen_buffer;
	}

	if (sub_draw_buf->width != draw_w || sub_draw_buf->height != draw_h) {
		if (sub_draw_buf->width != tmp_w * dest_pow_x || sub_draw_buf->height != tmp_h * dest_pow_y) {
			if (sub_stretched_screen_buffer.width != tmp_w * dest_pow_x || sub_stretched_screen_buffer.height != tmp_h * dest_pow_y) {
				initialize_screen_buffer(&sub_stretched_screen_buffer, tmp_w * dest_pow_x, tmp_h * dest_pow_y, COLORONCOLOR);
			}
			stretch_screen_buffer(sub_draw_buf, &sub_stretched_screen_buffer);
			sub_draw_buf = &sub_stretched_screen_buffer;
		}
	}

	HDC hdcSub = GetDC(sub_window_handle);
	// 余白部分（左右または上下のレターボックス）を黒塗り
	if (dest_x > 0) {
		PatBlt(hdcSub, 0, 0, dest_x, sub_h, BLACKNESS);
		PatBlt(hdcSub, dest_x + draw_w, 0, sub_w - (dest_x + draw_w), sub_h, BLACKNESS);
	}
	if (dest_y > 0) {
		PatBlt(hdcSub, 0, 0, sub_w, dest_y, BLACKNESS);
		PatBlt(hdcSub, 0, dest_y + draw_h, sub_w, sub_h - (dest_y + draw_h), BLACKNESS);
	}

	if (sub_draw_buf->width != draw_w || sub_draw_buf->height != draw_h) {
		SetStretchBltMode(hdcSub, COLORONCOLOR);
		StretchBlt(hdcSub, dest_x, dest_y, draw_w, draw_h,
			sub_draw_buf->hdcDib, 0, 0, sub_draw_buf->width, sub_draw_buf->height, SRCCOPY);
	}
	else {
		BitBlt(hdcSub, dest_x, dest_y, draw_w, draw_h, sub_draw_buf->hdcDib, 0, 0, SRCCOPY);
	}
	ReleaseDC(sub_window_handle, hdcSub);
}

void OSD::compose_fullscreen_dual_screen(int target_w, int target_h, bool is_aspect_4_3)
{
	memset(composed_screen_buffer.lpBmp, 0, composed_screen_buffer.lpDib->bmiHeader.biSizeImage);
	int slot_fm_w = is_aspect_4_3 ? 640 : vm_screen_width;
	int slot_fm_h = is_aspect_4_3 ? 480 : vm_window_height;
	int slot_vdp_w = is_aspect_4_3 ? 640 : SUB_SCREEN_WIDTH;
	int slot_vdp_h = is_aspect_4_3 ? 480 : SUB_SCREEN_HEIGHT;

	int fm_w = is_aspect_4_3 ? 533 : vm_screen_width;
	int fm_h = vm_window_height; // 400
	int vdp_w = is_aspect_4_3 ? 565 : SUB_SCREEN_WIDTH;
	int vdp_h = SUB_SCREEN_HEIGHT;  // 424

	int fm_slot_x = 0, fm_slot_y = 0, vdp_slot_x = 0, vdp_slot_y = 0;
	switch (config.asv99x8neo_sub_pos) {
	case VDP_SUB_POS_LEFT:
		fm_slot_x = slot_vdp_w;
		fm_slot_y = (target_h - slot_fm_h) / 2;
		vdp_slot_y = (target_h - slot_vdp_h) / 2;
		break;
	case VDP_SUB_POS_TOP:
		fm_slot_x = (target_w - slot_fm_w) / 2;
		fm_slot_y = slot_vdp_h;
		vdp_slot_x = (target_w - slot_vdp_w) / 2;
		break;
	case VDP_SUB_POS_BOTTOM:
		fm_slot_x = (target_w - slot_fm_w) / 2;
		vdp_slot_x = (target_w - slot_vdp_w) / 2;
		vdp_slot_y = slot_fm_h;
		break;
	case VDP_SUB_POS_RIGHT:
	default:
		fm_slot_y = (target_h - slot_fm_h) / 2;
		vdp_slot_x = slot_fm_w;
		vdp_slot_y = (target_h - slot_vdp_h) / 2;
		break;
	}

	int fm_off_x = fm_slot_x + (slot_fm_w - fm_w) / 2;
	int fm_off_y = fm_slot_y + (slot_fm_h - fm_h) / 2;
	int vdp_off_x = vdp_slot_x + (slot_vdp_w - vdp_w) / 2;
	int vdp_off_y = vdp_slot_y + (slot_vdp_h - vdp_h) / 2;

	SetStretchBltMode(composed_screen_buffer.hdcDib, HALFTONE);
	SetBrushOrgEx(composed_screen_buffer.hdcDib, 0, 0, NULL);
	StretchBlt(composed_screen_buffer.hdcDib, fm_off_x, fm_off_y, fm_w, fm_h,
		vm_screen_buffer.hdcDib, 0, 0, vm_screen_buffer.width, vm_screen_buffer.height, SRCCOPY);
	StretchBlt(composed_screen_buffer.hdcDib, vdp_off_x, vdp_off_y, vdp_w, vdp_h,
		vm_sub_screen_buffer.hdcDib, 0, 0, SUB_SCREEN_WIDTH, SUB_SCREEN_HEIGHT, SRCCOPY);
}

void OSD::compose_screen_buffer(int target_w, int target_h, bool is_aspect_4_3, int disp_mode)
{
	memset(composed_screen_buffer.lpBmp, 0, composed_screen_buffer.lpDib->bmiHeader.biSizeImage);
	scrntype_t black = RGB_COLOR(0, 0, 0);

	// 4:3 時は 1倍基準の有効サイズ（FM-7: 533x400, VDP: 565x424）で軽量に合成
	int fm_w = is_aspect_4_3 ? 533 : vm_screen_width;   // 533 or 640
	int fm_h = vm_window_height;                        // 400
	int vdp_w = is_aspect_4_3 ? 565 : SUB_SCREEN_WIDTH;   // 565 or 512
	int vdp_h = SUB_SCREEN_HEIGHT;                        // 424

	if (is_aspect_4_3) {
		if (comp_fm_work_buffer.width != fm_w || comp_fm_work_buffer.height != fm_h) {
			initialize_screen_buffer(&comp_fm_work_buffer, fm_w, fm_h, COLORONCOLOR);
		}
		SetStretchBltMode(comp_fm_work_buffer.hdcDib, COLORONCOLOR);
		StretchBlt(comp_fm_work_buffer.hdcDib, 0, 0, fm_w, fm_h,
			vm_screen_buffer.hdcDib, 0, 0, vm_screen_buffer.width, vm_screen_buffer.height, SRCCOPY);

		if (sub_shrinked_screen_buffer.width != vdp_w || sub_shrinked_screen_buffer.height != vdp_h) {
			initialize_screen_buffer(&sub_shrinked_screen_buffer, vdp_w, vdp_h, COLORONCOLOR);
		}
		SetStretchBltMode(sub_shrinked_screen_buffer.hdcDib, COLORONCOLOR);
		StretchBlt(sub_shrinked_screen_buffer.hdcDib, 0, 0, vdp_w, vdp_h,
			vm_sub_screen_buffer.hdcDib, 0, 0, SUB_SCREEN_WIDTH, SUB_SCREEN_HEIGHT, SRCCOPY);
	}

	int fm_x0 = (target_w - fm_w) / 2;
	int fm_y0 = (target_h - fm_h) / 2;
	int vdp_x0 = (target_w - vdp_w) / 2;
	int vdp_y0 = (target_h - vdp_h) / 2;

	bool fm7_top = (disp_mode != VDP_DISP_MODE_COMP_VDP);

	for (int y = 0; y < target_h; y++) {
		scrntype_t* dst = composed_screen_buffer.get_buffer(y);
		bool in_fm_y = (y >= fm_y0 && y < fm_y0 + fm_h);
		bool in_vdp_y = (y >= vdp_y0 && y < vdp_y0 + vdp_h);
		scrntype_t* src_fm = NULL;
		if (in_fm_y) {
			src_fm = is_aspect_4_3
				? comp_fm_work_buffer.get_buffer(y - fm_y0)
				: vm_screen_buffer.get_buffer((y - fm_y0) * vm_screen_buffer.height / fm_h);
		}
		scrntype_t* src_vdp = NULL;
		if (in_vdp_y) {
			src_vdp = is_aspect_4_3
				? sub_shrinked_screen_buffer.get_buffer(y - vdp_y0)
				: vm_sub_screen_buffer.get_buffer(y - vdp_y0);
		}

		for (int x = 0; x < target_w; x++) {
			bool in_fm = (in_fm_y && x >= fm_x0 && x < fm_x0 + fm_w);
			bool in_vdp = (in_vdp_y && x >= vdp_x0 && x < vdp_x0 + vdp_w);
			scrntype_t fm_col = in_fm
				? ((is_aspect_4_3 ? src_fm[x - fm_x0] : src_fm[(x - fm_x0) * vm_screen_buffer.width / fm_w]) & 0x00ffffff)
				: black;
			scrntype_t vdp_col = in_vdp ? (src_vdp[x - vdp_x0] & 0x00ffffff) : black;

			bool fm_is_black = (R_OF_COLOR(fm_col) <= 32 && G_OF_COLOR(fm_col) <= 32 && B_OF_COLOR(fm_col) <= 32);
			bool vdp_is_black = (R_OF_COLOR(vdp_col) <= 32 && G_OF_COLOR(vdp_col) <= 32 && B_OF_COLOR(vdp_col) <= 32);
			dst[x] = fm7_top ? (!fm_is_black ? fm_col : vdp_col) : (!vdp_is_black ? vdp_col : fm_col);
		}
	}
}
#endif

int OSD::draw_screen()
{
	// check avi file recording timing
	if(now_record_video && rec_video_run_frames <= 0) {
		return 0;
	}
	
	// draw screen
	if(vm_screen_buffer.width != vm_screen_width || vm_screen_buffer.height != vm_screen_height) {
		if(now_record_video) {
			stop_record_video();
//			stop_record_sound();
		}
		initialize_screen_buffer(&vm_screen_buffer, vm_screen_width, vm_screen_height, COLORONCOLOR);
	}
#ifdef USE_SCREEN_FILTER
	screen_skip_line = false;
#endif
	vm->draw_screen();


#ifndef ONE_BOARD_MICRO_COMPUTER
	// screen size was changed in vm->draw_screen()
	if (vm_screen_buffer.width != vm_screen_width || vm_screen_buffer.height != vm_screen_height) {
		return 0;
	}

#ifdef USE_AVSV99X8NEO
	int disp_mode = (config.asv99x8neo_chip_type != CONFIG_VDP_CHIP_NONE) ? config.asv99x8neo_disp_mode : VDP_DISP_MODE_FM7;
#if !(defined(_PHOENIXVM8) || defined(_PHOENIXVM8PLUS))
	bool can_comp_fm7 = false;
#if defined(_FM77AV_VARIANTS)
	int scr_w = 640, scr_h = 200;
	vm->get_screen_resolution(&scr_w, &scr_h);
	can_comp_fm7 = (config.asv99x8neo_chip_type == CONFIG_VDP_CHIP_V9938_ASV9938 && scr_h == 200);
#endif
	if ((disp_mode == VDP_DISP_MODE_COMP_FM7 && !can_comp_fm7) || disp_mode == VDP_DISP_MODE_COMP_VDP) {
		disp_mode = config.asv99x8neo_disp_mode = VDP_DISP_MODE_DUAL;
		PostMessage(main_window_handle, WM_RESIZE, 0L, 0L);
	}
#endif
	bool is_aspect_4_3 = host_window_mode ? (config.window_stretch_type != 0) : (config.fullscreen_stretch_type == 2);
	bool is_fullscreen_dual = (!host_window_mode && disp_mode == VDP_DISP_MODE_DUAL);
	bool is_horiz_dual = (config.asv99x8neo_sub_pos == VDP_SUB_POS_LEFT || config.asv99x8neo_sub_pos == VDP_SUB_POS_RIGHT);

	// 1. サブウィンドウ制御
	if (host_window_mode && disp_mode == VDP_DISP_MODE_DUAL && !IsIconic(main_window_handle)) {
		update_sub_vdp_window();
	}
	else if (sub_window_handle != NULL && IsWindowVisible(sub_window_handle)) {
		ShowWindow(sub_window_handle, SW_HIDE);
	}

	// 2. メイン側描画バッファの選択・合成（常にネイティブ解像度ベース）
	if (is_fullscreen_dual) {
		int fm_w = is_aspect_4_3 ? 640 : vm_screen_width;
		int fm_h = is_aspect_4_3 ? 480 : vm_window_height;
		int vdp_w = is_aspect_4_3 ? 640 : SUB_SCREEN_WIDTH;
		int vdp_h = is_aspect_4_3 ? 480 : SUB_SCREEN_HEIGHT;
		int target_w = is_horiz_dual ? (fm_w + vdp_w) : max(fm_w, vdp_w);
		int target_h = is_horiz_dual ? max(fm_h, vdp_h) : (fm_h + vdp_h);
		if (composed_screen_buffer.width != target_w || composed_screen_buffer.height != target_h) {
			initialize_screen_buffer(&composed_screen_buffer, target_w, target_h, COLORONCOLOR);
		}
		compose_fullscreen_dual_screen(target_w, target_h, is_aspect_4_3);
		draw_screen_buffer = &composed_screen_buffer;
	}
	else if (disp_mode == VDP_DISP_MODE_COMP_FM7 || disp_mode == VDP_DISP_MODE_COMP_VDP) {
		int target_w = is_aspect_4_3 ? 565 : max(vm_screen_width, SUB_SCREEN_WIDTH);   // 4:3=565, 1:1=640
		int target_h = is_aspect_4_3 ? 424 : max(vm_window_height, SUB_SCREEN_HEIGHT); // 424
		if (composed_screen_buffer.width != target_w || composed_screen_buffer.height != target_h) {
			initialize_screen_buffer(&composed_screen_buffer, target_w, target_h, COLORONCOLOR);
		}
		compose_screen_buffer(target_w, target_h, is_aspect_4_3, disp_mode);
		draw_screen_buffer = &composed_screen_buffer;
	}
	else if (disp_mode == VDP_DISP_MODE_VDP) {
		draw_screen_buffer = &vm_sub_screen_buffer;
	}
	else {
		draw_screen_buffer = &vm_screen_buffer;
	}
#else
	draw_screen_buffer = &vm_screen_buffer;
#endif

	// calculate screen size
	int base_win_w, base_win_h, base_win_w_asp, base_win_h_asp;
	get_current_base_window_size(&base_win_w, &base_win_h, &base_win_w_asp, &base_win_h_asp,
		vm_window_width, vm_window_height, vm_window_width_aspect, vm_window_height_aspect);

#ifdef USE_AVSV99X8NEO
	if (is_fullscreen_dual) {
		base_win_w = is_horiz_dual ? (vm_screen_width + SUB_SCREEN_WIDTH) : max(vm_screen_width, SUB_SCREEN_WIDTH);
		base_win_h = is_horiz_dual ? max(vm_window_height, SUB_SCREEN_HEIGHT) : (vm_window_height + SUB_SCREEN_HEIGHT);
		base_win_w_asp = is_horiz_dual ? 1280 : 640;
		base_win_h_asp = is_horiz_dual ? 480 : 960;
	}
#endif

	// calculate screen size
	bool is_rot90 = (config.rotate_type == 1 || config.rotate_type == 3);
	int tmp_width_aspect = is_rot90 ? base_win_h_asp : base_win_w_asp;
	int tmp_height_aspect = is_rot90 ? base_win_w_asp : base_win_h_asp;
	int tmp_width = is_rot90 ? base_win_h : base_win_w;
	int tmp_height = is_rot90 ? base_win_w : base_win_h;

	if (host_window_mode) {
		// window mode
#ifdef USE_AVSV99X8NEO
		if (config.window_stretch_type != 0) {
			// 4:3 モード時は 640x480 枠の中央に有効領域サイズ（FM-7: 533.333x400, VDP/合成: 565.333x424）を配置
			int std_h = is_rot90 ? host_window_width : host_window_height;
			double scale = (double)std_h / 480.0;
			int eff_w, eff_h;
			if (disp_mode == VDP_DISP_MODE_VDP || disp_mode == VDP_DISP_MODE_COMP_FM7 || disp_mode == VDP_DISP_MODE_COMP_VDP) {
				eff_w = (int)round(565.333 * scale);
				eff_h = (int)round(424.0 * scale);
			}
			else {
				eff_w = (int)round(533.333 * scale);
				eff_h = (int)round(400.0 * scale);
			}
			draw_screen_width = is_rot90 ? eff_h : eff_w;
			draw_screen_height = is_rot90 ? eff_w : eff_h;
		}
		else
#endif
		{
			draw_screen_width = host_window_width;
			draw_screen_height = host_window_height;
		}
	}
	else {
		// fullscreen mode
		if (config.fullscreen_stretch_type == 0) {
			// dot by dot
			int tmp_pow_x = host_window_width / tmp_width;
			int tmp_pow_y = host_window_height / tmp_height;
			int tmp_pow = 1;
			if (tmp_pow_y >= tmp_pow_x && tmp_pow_x > 1) {
				tmp_pow = tmp_pow_x;
			}
			else if (tmp_pow_x >= tmp_pow_y && tmp_pow_y > 1) {
				tmp_pow = tmp_pow_y;
			}
			draw_screen_width = tmp_width * tmp_pow;
			draw_screen_height = tmp_height * tmp_pow;
		}
		else if (config.fullscreen_stretch_type == 1) {
			// stretch (no aspect)
			draw_screen_width = (host_window_height * tmp_width) / tmp_height;
			draw_screen_height = host_window_height;
			if (draw_screen_width > host_window_width) {
				draw_screen_width = host_window_width;
				draw_screen_height = (host_window_width * tmp_height) / tmp_width;
			}
		}
		else if (config.fullscreen_stretch_type == 2) {
			// stretch (aspect)
			draw_screen_width = (host_window_height * tmp_width_aspect) / tmp_height_aspect;
			draw_screen_height = host_window_height;
			if (draw_screen_width > host_window_width) {
				draw_screen_width = host_window_width;
				draw_screen_height = (host_window_width * tmp_height_aspect) / tmp_width_aspect;
			}
		}
		else if (config.fullscreen_stretch_type == 3) {
			// stretch (fill)
			draw_screen_width = host_window_width;
			draw_screen_height = host_window_height;
		}
	}

	int dest_pow_x = (int)ceil((double)draw_screen_width / (double)tmp_width);
	int dest_pow_y = (int)ceil((double)draw_screen_height / (double)tmp_height);
//#ifdef USE_SCREEN_ROTATE
	int tmp_pow_x = (config.rotate_type == 1 || config.rotate_type == 3) ? dest_pow_y : dest_pow_x;
	int tmp_pow_y = (config.rotate_type == 1 || config.rotate_type == 3) ? dest_pow_x : dest_pow_y;
//#else
//	#define tmp_pow_x dest_pow_x
//	#define tmp_pow_y dest_pow_y
//#endif
	
#ifdef USE_SCREEN_FILTER
	// apply crt filter
	if (config.filter_type == SCREEN_FILTER_RGB) {
		int src_w = draw_screen_buffer->width;
		int src_h = draw_screen_buffer->height;
		// 4:3 モード時は非整数倍縮小による縦筋（モアレ）を防ぐため x1 フィルタを適用
		bool use_x1 = (host_window_mode && config.window_stretch_type != 0);
		int f_pow_x = use_x1 ? 1 : max(1, (tmp_width * tmp_pow_x) / src_w);
		int f_pow_y = use_x1 ? 1 : max(1, (tmp_height * tmp_pow_y) / src_h);
		if (filtered_screen_buffer.width != src_w * f_pow_x || filtered_screen_buffer.height != src_h * f_pow_y) {
			initialize_screen_buffer(&filtered_screen_buffer, src_w * f_pow_x, src_h * f_pow_y, COLORONCOLOR);
		}
		apply_rgb_filter_to_screen_buffer(draw_screen_buffer, &filtered_screen_buffer);
		draw_screen_buffer = &filtered_screen_buffer;
	}
	else if (config.filter_type == SCREEN_FILTER_RF) {
		// FIXME
	}
#endif
	//#ifdef USE_SCREEN_ROTATE
	// rotate screen
	if(config.rotate_type == 1 || config.rotate_type == 3) {
		if(rotated_screen_buffer.width != draw_screen_buffer->height || rotated_screen_buffer.height != draw_screen_buffer->width) {
			initialize_screen_buffer(&rotated_screen_buffer, draw_screen_buffer->height, draw_screen_buffer->width, COLORONCOLOR);
		}
		rotate_screen_buffer(draw_screen_buffer, &rotated_screen_buffer);
		draw_screen_buffer = &rotated_screen_buffer;
	} else if(config.rotate_type == 2) {
		if(rotated_screen_buffer.width != draw_screen_buffer->width || rotated_screen_buffer.height != draw_screen_buffer->height) {
			initialize_screen_buffer(&rotated_screen_buffer, draw_screen_buffer->width, draw_screen_buffer->height, COLORONCOLOR);
		}
		rotate_screen_buffer(draw_screen_buffer, &rotated_screen_buffer);
		draw_screen_buffer = &rotated_screen_buffer;
	}
//#endif
	// stretch screen
	// 4:3合成・センタリング処理等で既に目標サイズ(draw_screen_width x draw_screen_height)になっている場合は二重拡大しない
	{
		if (draw_screen_buffer->width != draw_screen_width || draw_screen_buffer->height != draw_screen_height) {
			if (shrinked_screen_buffer.width != draw_screen_width || shrinked_screen_buffer.height != draw_screen_height) {
				initialize_screen_buffer(&shrinked_screen_buffer, draw_screen_width, draw_screen_height, COLORONCOLOR);
			}
			stretch_screen_buffer(draw_screen_buffer, &shrinked_screen_buffer);
			draw_screen_buffer = &shrinked_screen_buffer;
		}
	}

	// initialize d2d1/d3d9 surface
#ifdef SUPPORT_D2D1
	static bool prev_use_d2d1 = config.use_d2d1;
	static bool prev_use_dcrender = (host_window_mode && config.show_status_bar);
#endif
#ifdef SUPPORT_D3D9
	static bool prev_use_d3d9 = config.use_d3d9;
	static bool prev_wait_vsync = config.wait_vsync;
#endif
	static int prev_window_width = 0, prev_window_height = 0;
	static int prev_screen_width = 0, prev_screen_height = 0;
	
	if(
#ifdef SUPPORT_D2D1
		prev_use_d2d1 != config.use_d2d1 || prev_use_dcrender != (host_window_mode && config.show_status_bar) ||
#endif
#ifdef SUPPORT_D3D9
		prev_use_d3d9 != config.use_d3d9 || prev_wait_vsync != config.wait_vsync || (prev_use_d3d9 && d3d9_device_lost) ||
#endif
		prev_window_width != host_window_width || prev_window_height != host_window_height
	) {
#ifdef SUPPORT_D2D1
		if(config.use_d2d1) {
			config.use_d2d1 = initialize_d2d1();
		} else {
			release_d2d1();
		}
		prev_use_d2d1 = config.use_d2d1;
		prev_use_dcrender = (host_window_mode && config.show_status_bar);
#endif
#ifdef SUPPORT_D3D9
		if(config.use_d3d9) {
			config.use_d3d9 = initialize_d3d9();
		} else {
			release_d3d9();
		}
		d3d9_device_lost = false;
		prev_use_d3d9 = config.use_d3d9;
		prev_wait_vsync = config.wait_vsync;
#endif
		prev_window_width = host_window_width;
		prev_window_height = host_window_height;
		prev_screen_width = prev_screen_height = 0;
	}
	if(prev_screen_width != draw_screen_buffer->width || prev_screen_height != draw_screen_buffer->height) {
#ifdef SUPPORT_D2D1
		if(config.use_d2d1) {
			config.use_d2d1 = initialize_d2d1_surface(draw_screen_buffer);
		}
#endif
#ifdef SUPPORT_D3D9
		if(config.use_d3d9) {
			config.use_d3d9 = initialize_d3d9_surface(draw_screen_buffer);
		}
#endif
		prev_screen_width = draw_screen_buffer->width;
		prev_screen_height = draw_screen_buffer->height;
	}
	
#ifdef SUPPORT_D2D1
	if(config.use_d2d1) {
		// copy screen to d2d1 offscreen surface
		copy_to_d2d1_surface(draw_screen_buffer);
	} else
#endif
#ifdef SUPPORT_D3D9
	if(config.use_d3d9) {
		// copy screen to d3d9 offscreen surface
		copy_to_d3d9_surface(draw_screen_buffer);
	} else
#endif
	{
		if (draw_screen_buffer->width != draw_screen_width || draw_screen_buffer->height != draw_screen_height) {
			if (shrinked_screen_buffer.width != draw_screen_width || shrinked_screen_buffer.height != draw_screen_height) {
				initialize_screen_buffer(&shrinked_screen_buffer, draw_screen_width, draw_screen_height, HALFTONE);
			}
			stretch_screen_buffer(draw_screen_buffer, &shrinked_screen_buffer);
			draw_screen_buffer = &shrinked_screen_buffer;
		}
	}
#endif
	
#ifndef _UNITY
	// MARU: ここが実質的なウィンドウ描画？
	// invalidate window
#ifdef ONE_BOARD_MICRO_COMPUTER
	if(first_invalidate) {
//		InvalidateRect(main_window_handle, NULL, TRUE);
		RECT rect = { 0, 0, host_window_width, host_window_height };
		InvalidateRect(main_window_handle, &rect, TRUE);
	} else {
#ifdef MAX_DRAW_RANGES
		for(int i = 0; i < MAX_DRAW_RANGES; i++) {
#else
		for(int i = 0; i < vm->max_draw_ranges(); i++) { // for TK-80BS
#endif
			int x = vm_ranges[i].x;
			int y = vm_ranges[i].y;
			int w = vm_ranges[i].width;
			int h = vm_ranges[i].height;
			RECT rect = { x, y, x + w, y + h };
			InvalidateRect(main_window_handle, &rect, FALSE);
		}
	}
#else
//	InvalidateRect(main_window_handle, NULL, first_invalidate);
	RECT rect = { 0, 0, host_window_width, host_window_height };
	InvalidateRect(main_window_handle, &rect, first_invalidate);
#endif
	UpdateWindow(main_window_handle);
#endif
	first_draw_screen = self_invalidate = true;
	
	// record avi file
	if(now_record_video) {
		return add_video_frames();
	} else {
		return 1;
	}
}

void OSD::invalidate_screen()
{
#ifndef _UNITY
//	InvalidateRect(main_window_handle, NULL, TRUE);
	RECT rect = { 0, 0, host_window_width, host_window_height };
	InvalidateRect(main_window_handle, &rect, TRUE);
#endif
}

void OSD::update_screen(HDC hdc)
{
#ifdef ONE_BOARD_MICRO_COMPUTER
#ifndef BITMAP_OFFSET_X
#define BITMAP_OFFSET_X 0
#endif
#ifndef BITMAP_OFFSET_Y
#define BITMAP_OFFSET_Y 0
#endif
	if(first_invalidate || !self_invalidate) {
#if 1
		// load png from resource
		HRSRC hResource = FindResource(instance_handle, _T("IDI_BITMAP_BOARD"), _T("IMAGE"));
		if(hResource != NULL) {
			const void* pResourceData = LockResource(LoadResource(instance_handle, hResource));
			if(pResourceData != NULL) {
				DWORD dwResourceSize = SizeofResource(instance_handle, hResource);
				HGLOBAL hResourceBuffer = GlobalAlloc(GMEM_MOVEABLE, dwResourceSize);
				if(hResourceBuffer != NULL) {
					void* pResourceBuffer = GlobalLock(hResourceBuffer);
					if(pResourceBuffer != NULL) {
						CopyMemory(pResourceBuffer, pResourceData, dwResourceSize);
						IStream* pIStream = NULL;
						if(CreateStreamOnHGlobal(hResourceBuffer, FALSE, &pIStream) == S_OK) {
							Gdiplus::Bitmap *pBitmap = Gdiplus::Bitmap::FromStream(pIStream);
							if(pBitmap != NULL) {
								Gdiplus::Graphics graphics(hdc);
								graphics.DrawImage(pBitmap, BITMAP_OFFSET_X, BITMAP_OFFSET_Y);
								delete pBitmap;
							}
						}
					}
					GlobalUnlock(hResourceBuffer);
				}
				GlobalFree(hResourceBuffer);
			}
		}
#else
		// load bitmap from resource
		HDC hmdc = CreateCompatibleDC(hdc);
		HBITMAP hBitmap = LoadBitmap(instance_handle, _T("IDI_BITMAP_BOARD"));
		BITMAP bmp;
		GetObject(hBitmap, sizeof(BITMAP), &bmp);
		int w = (int)bmp.bmWidth;
		int h = (int)bmp.bmHeight;
		HBITMAP hOldBitmap = (HBITMAP)SelectObject(hmdc, hBitmap);
		BitBlt(hdc, BITMAP_OFFSET_X, BITMAP_OFFSET_Y, w, h, hmdc, 0, 0, SRCCOPY);
		SelectObject(hmdc, hOldBitmap);
		DeleteObject(hBitmap);
		DeleteDC(hmdc);
#endif
	}
	if(first_draw_screen) {
		// 7-seg LEDs
#ifdef MAX_DRAW_RANGES
		for(int i = 0; i < MAX_DRAW_RANGES; i++) {
#else
		for(int i = 0; i < vm->max_draw_ranges(); i++) { // for TK-80BS
#endif
			int x = vm_ranges[i].x;
			int y = vm_ranges[i].y;
			int w = vm_ranges[i].width;
			int h = vm_ranges[i].height;
			BitBlt(hdc, x, y, w, h, vm_screen_buffer.hdcDib, x, y, SRCCOPY);
		}
		first_invalidate = self_invalidate = false;
	}
#else
	if(first_draw_screen) {
#ifndef _UNITY			// MARU
		int dest_x = (host_window_width - draw_screen_width) / 2;
		int dest_y = (host_window_height - draw_screen_height) / 2;
		
#ifdef SUPPORT_D2D1
		if(config.use_d2d1) {
			update_d2d1_screen(dest_x, dest_y);
		} else
#endif
#ifdef SUPPORT_D3D9
		if(config.use_d3d9) {
			update_d3d9_screen(dest_x, dest_y);
		} else
#endif
		{
			if (dest_x > 0) {
				PatBlt(hdc, 0, 0, dest_x, host_window_height, BLACKNESS);
				PatBlt(hdc, dest_x + draw_screen_width, 0, host_window_width - (dest_x + draw_screen_width), host_window_height, BLACKNESS);
			}
			if (dest_y > 0) {
				PatBlt(hdc, 0, 0, host_window_width, dest_y, BLACKNESS);
				PatBlt(hdc, 0, dest_y + draw_screen_height, host_window_width, host_window_height - (dest_y + draw_screen_height), BLACKNESS);
			}
			if (draw_screen_buffer->width != draw_screen_width || draw_screen_buffer->height != draw_screen_height) {
				SetStretchBltMode(hdc, HALFTONE);
				SetBrushOrgEx(hdc, 0, 0, NULL);
				StretchBlt(hdc, dest_x, dest_y, draw_screen_width, draw_screen_height,
					draw_screen_buffer->hdcDib, 0, 0, draw_screen_buffer->width, draw_screen_buffer->height, SRCCOPY);
			}
			else {
				BitBlt(hdc, dest_x, dest_y, draw_screen_width, draw_screen_height, draw_screen_buffer->hdcDib, 0, 0, SRCCOPY);
			}
		}
#endif				// _UNITY
		first_invalidate = self_invalidate = false;
	}
#endif
}

void OSD::initialize_screen_buffer(bitmap_t *buffer, int width, int height, int mode)
{
	release_screen_buffer(buffer);
	
	HDC hdc = GetDC(main_window_handle);
	buffer->hdcDib = CreateCompatibleDC(hdc);
#if defined(_RGB565)
	// thanks PC8801MA改
	buffer->lpBuf = (LPBYTE)GlobalAlloc(GPTR, sizeof(BITMAPINFOHEADER) + sizeof(DWORD) * 3);
#else
	buffer->lpBuf = (LPBYTE)GlobalAlloc(GPTR, sizeof(BITMAPINFO));
#endif
	buffer->lpDib = (LPBITMAPINFO)(buffer->lpBuf);
	memset(&buffer->lpDib->bmiHeader, 0, sizeof(BITMAPINFOHEADER));
	buffer->lpDib->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	buffer->lpDib->bmiHeader.biWidth = width;
	buffer->lpDib->bmiHeader.biHeight = height;
	buffer->lpDib->bmiHeader.biPlanes = 1;
#if defined(_RGB555)
	buffer->lpDib->bmiHeader.biBitCount = 16;
	buffer->lpDib->bmiHeader.biCompression = BI_RGB;
	buffer->lpDib->bmiHeader.biSizeImage = width * height * 2;
#elif defined(_RGB565)
	buffer->lpDib->bmiHeader.biBitCount = 16;
	buffer->lpDib->bmiHeader.biCompression = BI_BITFIELDS;
	LPDWORD lpBf = (LPDWORD)buffer->lpDib->bmiColors;
	lpBf[0] = 0x1f << 11;
	lpBf[1] = 0x3f << 5;
	lpBf[2] = 0x1f << 0;
	buffer->lpDib->bmiHeader.biSizeImage = width * height * 2;
#elif defined(_RGB888)
	buffer->lpDib->bmiHeader.biBitCount = 32;
	buffer->lpDib->bmiHeader.biCompression = BI_RGB;
	buffer->lpDib->bmiHeader.biSizeImage = width * height * 4;
#endif
	buffer->lpDib->bmiHeader.biXPelsPerMeter = 0;
	buffer->lpDib->bmiHeader.biYPelsPerMeter = 0;
	buffer->lpDib->bmiHeader.biClrUsed = 0;
	buffer->lpDib->bmiHeader.biClrImportant = 0;
	buffer->hBmp = CreateDIBSection(hdc, buffer->lpDib, DIB_RGB_COLORS, (PVOID*)&(buffer->lpBmp), NULL, 0);
	buffer->hOldBmp = (HBITMAP)SelectObject(buffer->hdcDib, buffer->hBmp);
	ReleaseDC(main_window_handle, hdc);
	SetStretchBltMode(buffer->hdcDib, mode);
	
	buffer->width = width;
	buffer->height = height;
}

void OSD::release_screen_buffer(bitmap_t *buffer)
{
	if(buffer->initialized()) {
		if(buffer->hdcDib != NULL && buffer->hOldBmp != NULL) {
			SelectObject(buffer->hdcDib, buffer->hOldBmp);
		}
		if(buffer->hBmp != NULL) {
			DeleteObject(buffer->hBmp);
			buffer->hBmp = NULL;
		}
		if(buffer->lpBuf != NULL) {
			GlobalFree(buffer->lpBuf);
			buffer->lpBuf = NULL;
		}
		if(buffer->hdcDib != NULL) {
			DeleteDC(buffer->hdcDib);
			buffer->hdcDib = NULL;
		}
	}
	memset(buffer, 0, sizeof(bitmap_t));
}

#ifdef USE_SCREEN_FILTER
#define _3_8(v) (((((v) * 3) >> 3) * 180) >> 8)
#define _5_8(v) (((((v) * 3) >> 3) * 180) >> 8)
#define _8_8(v) (((v) * 180) >> 8)

static uint32_t lut_r_8[320], lut_g_8[320], lut_b_8[320];
static uint32_t lut_r_5[320], lut_g_5[320], lut_b_5[320];
static uint32_t lut_r_3[320], lut_g_3[320], lut_b_3[320];
static uint32_t lut_rgb_8[320], lut_rgb_5[320], lut_rgb_3[320];
static bool rgb_lut_initialized = false;

static void init_rgb_filter_lut()
{
	if (rgb_lut_initialized) return;
	for (int i = 0; i < 320; i++) {
		uint32_t v8 = 32 + _8_8(i);
		uint32_t v5 = 32 + _5_8(i);
		uint32_t v3 = 32 + _3_8(i);

		lut_r_8[i] = v8 << 16;
		lut_g_8[i] = v8 << 8;
		lut_b_8[i] = v8;

		lut_r_5[i] = v5 << 16;
		lut_g_5[i] = v5 << 8;
		lut_b_5[i] = v5;

		lut_r_3[i] = v3 << 16;
		lut_g_3[i] = v3 << 8;
		lut_b_3[i] = v3;

		lut_rgb_8[i] = v8;
		lut_rgb_5[i] = 16 + _5_8(i);
		lut_rgb_3[i] = v3;
	}
	rgb_lut_initialized = true;
}

void OSD::apply_rgb_filter_to_screen_buffer(bitmap_t *source, bitmap_t *dest)
{
	init_rgb_filter_lut();

	if (source->width * 6 == dest->width && source->height * 6 == dest->height) {
		// FM-77AV: 320x200 -> 640x400 -> 1920x1200
		if (tmp_filtered_screen_buffer.width != source->width * 2 || tmp_filtered_screen_buffer.height != source->height * 2) {
			initialize_screen_buffer(&tmp_filtered_screen_buffer, source->width * 2, source->height * 2, COLORONCOLOR);
		}
		stretch_screen_buffer(source, &tmp_filtered_screen_buffer);
		screen_skip_line = true;
		apply_rgb_filter_x3_y3(&tmp_filtered_screen_buffer, dest);
	}
	else if (source->width * 3 == dest->width && source->height * 6 == dest->height) {
		// FM-77AV: 640x200 -> 640x400 -> 1920x1200
		if (tmp_filtered_screen_buffer.width != source->width || tmp_filtered_screen_buffer.height != source->height * 2) {
			initialize_screen_buffer(&tmp_filtered_screen_buffer, source->width, source->height * 2, COLORONCOLOR);
		}
		stretch_screen_buffer(source, &tmp_filtered_screen_buffer);
		screen_skip_line = true;
		apply_rgb_filter_x3_y3(&tmp_filtered_screen_buffer, dest);
	}
	else if (source->width * 4 == dest->width && source->height * 4 == dest->height) {
		// FM-77AV: 320x200 -> 640x400 -> 1280x800
		if (tmp_filtered_screen_buffer.width != source->width * 2 || tmp_filtered_screen_buffer.height != source->height * 2) {
			initialize_screen_buffer(&tmp_filtered_screen_buffer, source->width * 2, source->height * 2, COLORONCOLOR);
		}
		stretch_screen_buffer(source, &tmp_filtered_screen_buffer);
		screen_skip_line = true;
		apply_rgb_filter_x2_y2(&tmp_filtered_screen_buffer, dest);
	}
	else if (source->width * 2 == dest->width && source->height * 4 == dest->height) {
		// FM-77AV: 640x200 -> 640x400 -> 1280x800
		if (tmp_filtered_screen_buffer.width != source->width || tmp_filtered_screen_buffer.height != source->height * 2) {
			initialize_screen_buffer(&tmp_filtered_screen_buffer, source->width, source->height * 2, COLORONCOLOR);
		}
		stretch_screen_buffer(source, &tmp_filtered_screen_buffer);
		screen_skip_line = true;
		apply_rgb_filter_x2_y2(&tmp_filtered_screen_buffer, dest);
	}
	else if (source->width * 3 == dest->width && source->height * 3 == dest->height) {
		apply_rgb_filter_x3_y3(source, dest);
	}
	else if (source->width * 3 == dest->width && source->height * 2 == dest->height) {
		apply_rgb_filter_x3_y2(source, dest);
	}
	else if (source->width * 2 == dest->width && source->height * 3 == dest->height) {
		apply_rgb_filter_x2_y3(source, dest);
	}
	else if (source->width * 2 == dest->width && source->height * 2 == dest->height) {
		apply_rgb_filter_x2_y2(source, dest);
	}
	else if (source->width != dest->width || source->height != dest->height) {
		if (tmp_filtered_screen_buffer.width != source->width || tmp_filtered_screen_buffer.height != source->height) {
			initialize_screen_buffer(&tmp_filtered_screen_buffer, source->width, source->height, COLORONCOLOR);
		}
		apply_rgb_filter_x1_y1(source, &tmp_filtered_screen_buffer);
		stretch_screen_buffer(&tmp_filtered_screen_buffer, dest);
	}
	else {
		apply_rgb_filter_x1_y1(source, dest);
	}
}

void OSD::apply_rgb_filter_x3_y3(bitmap_t *source, bitmap_t *dest)
{
	int width = source->width;
	int height = source->height;

	if (!screen_skip_line) {
		for (int y = 0; y < height; y++) {
			int yy = y * 3;
			scrntype_t* src = source->get_buffer(y);
			scrntype_t* out1 = dest->get_buffer(yy + 0);
			scrntype_t* out2 = dest->get_buffer(yy + 1);
			scrntype_t* out3 = dest->get_buffer(yy + 2);
			uint8_t r0[2048], g0[2048], b0[2048], t0[2048];
			uint8_t r1[2048], g1[2048], b1[2048];
			r1[0] = g1[0] = b1[0] = 0;
			r1[width + 1] = g1[width + 1] = b1[width + 1] = 0;

			for (int x = 1; x <= width; x++) {
				scrntype_t c = src[x - 1];
				t0[x] = A_OF_COLOR(c);
				r0[x] = R_OF_COLOR(c);
				g0[x] = G_OF_COLOR(c);
				b0[x] = B_OF_COLOR(c);
				r1[x] = r0[x] >> 3;
				g1[x] = g0[x] >> 3;
				b1[x] = b0[x] >> 3;
			}
			for (int x = 1, xx = 0; x <= width; x++, xx += 3) {
				uint32_t r = r1[x - 1] + r0[x] + r1[x + 1];
				uint32_t g = g1[x - 1] + g0[x] + g1[x + 1];
				uint32_t b = b1[x - 1] + b0[x] + b1[x + 1];
				uint32_t cr = lut_r_8[r];
				uint32_t cg = lut_g_8[g];
				uint32_t cb = lut_b_8[b];
				out1[xx] = out2[xx] = cr;
				out1[xx + 1] = out2[xx + 1] = cg;
				out1[xx + 2] = out2[xx + 2] = cb;
				if (t0[x]) {
					out3[xx] = cr;
					out3[xx + 1] = cg;
					out3[xx + 2] = cb;
				}
				else {
					out3[xx] = lut_r_5[r];
					out3[xx + 1] = lut_g_5[g];
					out3[xx + 2] = lut_b_5[b];
				}
			}
		}
	}
	else {
		for (int y = 0; y < height; y += 2) {
			int yy = y * 3;
			scrntype_t* src = source->get_buffer(y);
			scrntype_t* out1 = dest->get_buffer(yy + 0);
			scrntype_t* out2 = dest->get_buffer(yy + 1);
			scrntype_t* out3 = dest->get_buffer(yy + 2);
			scrntype_t* out4 = dest->get_buffer(yy + 3);
			scrntype_t* out5 = dest->get_buffer(yy + 4);
			scrntype_t* out6 = dest->get_buffer(yy + 5);
			uint8_t r0[2048], g0[2048], b0[2048], t0[2048];
			uint8_t r1[2048], g1[2048], b1[2048];
			r1[0] = g1[0] = b1[0] = 0;
			r1[width + 1] = g1[width + 1] = b1[width + 1] = 0;

			for (int x = 1; x <= width; x++) {
				scrntype_t c = src[x - 1];
				t0[x] = A_OF_COLOR(c);
				r0[x] = R_OF_COLOR(c);
				g0[x] = G_OF_COLOR(c);
				b0[x] = B_OF_COLOR(c);
				r1[x] = r0[x] >> 3;
				g1[x] = g0[x] >> 3;
				b1[x] = b0[x] >> 3;
			}
			for (int x = 1, xx = 0; x <= width; x++, xx += 3) {
				uint32_t r = r1[x - 1] + r0[x] + r1[x + 1];
				uint32_t g = g1[x - 1] + g0[x] + g1[x + 1];
				uint32_t b = b1[x - 1] + b0[x] + b1[x + 1];
				uint32_t cr = lut_r_8[r];
				uint32_t cg = lut_g_8[g];
				uint32_t cb = lut_b_8[b];
				out1[xx] = out2[xx] = out3[xx] = out4[xx] = cr;
				out1[xx + 1] = out2[xx + 1] = out3[xx + 1] = out4[xx + 1] = cg;
				out1[xx + 2] = out2[xx + 2] = out3[xx + 2] = out4[xx + 2] = cb;
				if (t0[x]) {
					out5[xx] = out6[xx] = cr;
					out5[xx + 1] = out6[xx + 1] = cg;
					out5[xx + 2] = out6[xx + 2] = cb;
				}
				else {
					out5[xx] = out6[xx] = lut_r_5[r];
					out5[xx + 1] = out6[xx + 1] = lut_g_5[g];
					out5[xx + 2] = out6[xx + 2] = lut_b_5[b];
				}
			}
		}
	}
}

void OSD::apply_rgb_filter_x3_y2(bitmap_t *source, bitmap_t *dest)
{
	int width = source->width;
	int height = source->height;

	if (!screen_skip_line) {
		for (int y = 0; y < height; y++) {
			int yy = y * 2;
			scrntype_t* src = source->get_buffer(y);
			scrntype_t* out1 = dest->get_buffer(yy + 0);
			scrntype_t* out2 = dest->get_buffer(yy + 1);
			uint8_t r0[2048], g0[2048], b0[2048], t0[2048];
			uint8_t r1[2048], g1[2048], b1[2048];
			r1[0] = g1[0] = b1[0] = 0;
			r1[width + 1] = g1[width + 1] = b1[width + 1] = 0;

			for (int x = 1; x <= width; x++) {
				scrntype_t c = src[x - 1];
				t0[x] = A_OF_COLOR(c);
				r0[x] = R_OF_COLOR(c);
				g0[x] = G_OF_COLOR(c);
				b0[x] = B_OF_COLOR(c);
				r1[x] = r0[x] >> 3;
				g1[x] = g0[x] >> 3;
				b1[x] = b0[x] >> 3;
			}
			for (int x = 1, xx = 0; x <= width; x++, xx += 3) {
				uint32_t r = r1[x - 1] + r0[x] + r1[x + 1];
				uint32_t g = g1[x - 1] + g0[x] + g1[x + 1];
				uint32_t b = b1[x - 1] + b0[x] + b1[x + 1];
				out1[xx] = lut_r_8[r];
				out1[xx + 1] = lut_g_8[g];
				out1[xx + 2] = lut_b_8[b];
				if (t0[x]) {
					out2[xx] = lut_r_8[r];
					out2[xx + 1] = lut_g_8[g];
					out2[xx + 2] = lut_b_8[b];
				}
				else {
					out2[xx] = lut_r_5[r];
					out2[xx + 1] = lut_g_5[g];
					out2[xx + 2] = lut_b_5[b];
				}
			}
		}
	}
	else {
		for (int y = 0; y < height; y += 2) {
			int yy = y * 2;
			scrntype_t* src = source->get_buffer(y);
			scrntype_t* out1 = dest->get_buffer(yy + 0);
			scrntype_t* out2 = dest->get_buffer(yy + 1);
			scrntype_t* out3 = dest->get_buffer(yy + 2);
			scrntype_t* out4 = dest->get_buffer(yy + 3);
			uint8_t r0[2048], g0[2048], b0[2048], t0[2048];
			uint8_t r1[2048], g1[2048], b1[2048];
			r1[0] = g1[0] = b1[0] = 0;
			r1[width + 1] = g1[width + 1] = b1[width + 1] = 0;

			for (int x = 1; x <= width; x++) {
				scrntype_t c = src[x - 1];
				t0[x] = A_OF_COLOR(c);
				r0[x] = R_OF_COLOR(c);
				g0[x] = G_OF_COLOR(c);
				b0[x] = B_OF_COLOR(c);
				r1[x] = r0[x] >> 3;
				g1[x] = g0[x] >> 3;
				b1[x] = b0[x] >> 3;
			}
			for (int x = 1, xx = 0; x <= width; x++, xx += 3) {
				uint32_t r = r1[x - 1] + r0[x] + r1[x + 1];
				uint32_t g = g1[x - 1] + g0[x] + g1[x + 1];
				uint32_t b = b1[x - 1] + b0[x] + b1[x + 1];
				uint32_t cr = lut_r_8[r];
				uint32_t cg = lut_g_8[g];
				uint32_t cb = lut_b_8[b];
				out1[xx] = out2[xx] = out3[xx] = cr;
				out1[xx + 1] = out2[xx + 1] = out3[xx + 1] = cg;
				out1[xx + 2] = out2[xx + 2] = out3[xx + 2] = cb;
				if (t0[x]) {
					out4[xx] = cr;
					out4[xx + 1] = cg;
					out4[xx + 2] = cb;
				}
				else {
					out4[xx] = lut_r_5[r];
					out4[xx + 1] = lut_g_5[g];
					out4[xx + 2] = lut_b_5[b];
				}
			}
		}
	}
}

void OSD::apply_rgb_filter_x2_y3(bitmap_t *source, bitmap_t *dest)
{
	int width = source->width;
	int height = source->height;

	if (!screen_skip_line) {
		for (int y = 0; y < height; y++) {
			int yy = y * 3;
			scrntype_t* src = source->get_buffer(y);
			scrntype_t* out1 = dest->get_buffer(yy + 0);
			scrntype_t* out2 = dest->get_buffer(yy + 1);
			scrntype_t* out3 = dest->get_buffer(yy + 2);
			uint8_t r0[2048], g0[2048], b0[2048], t0[2048];
			uint8_t r1[2048], g1[2048], b1[2048];
			r1[0] = g1[0] = b1[0] = 0;
			r1[width + 1] = g1[width + 1] = b1[width + 1] = 0;
			for (int x = 1; x <= width; x++) {
				scrntype_t c = src[x - 1];
				t0[x] = A_OF_COLOR(c);
				r0[x] = R_OF_COLOR(c);
				g0[x] = G_OF_COLOR(c);
				b0[x] = B_OF_COLOR(c);
				r1[x] = r0[x] >> 3;
				g1[x] = g0[x] >> 3;
				b1[x] = b0[x] >> 3;
			}
			for (int x = 1, xx = 0; x <= width; x++, xx += 2) {
				uint32_t r = r1[x - 1] + r0[x] + r1[x + 1];
				uint32_t g = g1[x - 1] + g0[x] + g1[x + 1];
				uint32_t b = b1[x - 1] + b0[x] + b1[x + 1];
				scrntype_t c1 = RGB_COLOR(lut_rgb_8[r], lut_rgb_8[g], lut_rgb_8[b]);
				scrntype_t c2 = RGB_COLOR(lut_rgb_5[r], lut_rgb_5[g], lut_rgb_5[b]);
				out1[xx] = out2[xx] = c1;
				out1[xx + 1] = out2[xx + 1] = c2;
				if (t0[x]) {
					out3[xx] = c1;
					out3[xx + 1] = c2;
				}
				else {
					out3[xx] = RGB_COLOR(lut_rgb_3[r], lut_rgb_3[g], lut_rgb_3[b]);
					out3[xx + 1] = c2;
				}
			}
		}
	}
	else {
		for (int y = 0; y < height; y += 2) {
			int yy = y * 3;
			scrntype_t* src = source->get_buffer(y);
			scrntype_t* out1 = dest->get_buffer(yy + 0);
			scrntype_t* out2 = dest->get_buffer(yy + 1);
			scrntype_t* out3 = dest->get_buffer(yy + 2);
			scrntype_t* out4 = dest->get_buffer(yy + 3);
			scrntype_t* out5 = dest->get_buffer(yy + 4);
			scrntype_t* out6 = dest->get_buffer(yy + 5);
			uint8_t r0[2048], g0[2048], b0[2048], t0[2048];
			uint8_t r1[2048], g1[2048], b1[2048];
			r1[0] = g1[0] = b1[0] = 0;
			r1[width + 1] = g1[width + 1] = b1[width + 1] = 0;
			for (int x = 1; x <= width; x++) {
				scrntype_t c = src[x - 1];
				t0[x] = A_OF_COLOR(c);
				r0[x] = R_OF_COLOR(c);
				g0[x] = G_OF_COLOR(c);
				b0[x] = B_OF_COLOR(c);
				r1[x] = r0[x] >> 3;
				g1[x] = g0[x] >> 3;
				b1[x] = b0[x] >> 3;
			}
			for (int x = 1, xx = 0; x <= width; x++, xx += 2) {
				uint32_t r = r1[x - 1] + r0[x] + r1[x + 1];
				uint32_t g = g1[x - 1] + g0[x] + g1[x + 1];
				uint32_t b = b1[x - 1] + b0[x] + b1[x + 1];
				scrntype_t c1 = RGB_COLOR(lut_rgb_8[r], lut_rgb_8[g], lut_rgb_8[b]);
				scrntype_t c2 = RGB_COLOR(lut_rgb_5[r], lut_rgb_5[g], lut_rgb_5[b]);
				out1[xx] = out2[xx] = out3[xx] = out4[xx] = c1;
				out1[xx + 1] = out2[xx + 1] = out3[xx + 1] = out4[xx + 1] = c2;
				if (t0[x]) {
					out5[xx] = out6[xx] = c1;
					out5[xx + 1] = out6[xx + 1] = c2;
				}
				else {
					out5[xx] = out6[xx] = RGB_COLOR(lut_rgb_3[r], lut_rgb_3[g], lut_rgb_3[b]);
					out5[xx + 1] = out6[xx + 1] = c2;
				}
			}
		}
	}
}
void OSD::apply_rgb_filter_x2_y2(bitmap_t *source, bitmap_t *dest)
{
	int width = source->width;
	int height = source->height;
	if (!screen_skip_line) {
		for (int y = 0; y < height; y++) {
			int yy = y * 2;
			scrntype_t* src = source->get_buffer(y);
			scrntype_t* out1 = dest->get_buffer(yy + 0);
			scrntype_t* out2 = dest->get_buffer(yy + 1);
			uint8_t r0[2048], g0[2048], b0[2048], t0[2048];
			uint8_t r1[2048], g1[2048], b1[2048];
			r1[0] = g1[0] = b1[0] = 0;
			r1[width + 1] = g1[width + 1] = b1[width + 1] = 0;
			for (int x = 1; x <= width; x++) {
				scrntype_t c = src[x - 1];
				t0[x] = A_OF_COLOR(c);
				r0[x] = R_OF_COLOR(c);
				g0[x] = G_OF_COLOR(c);
				b0[x] = B_OF_COLOR(c);
				r1[x] = r0[x] >> 3;
				g1[x] = g0[x] >> 3;
				b1[x] = b0[x] >> 3;
			}
			for (int x = 1, xx = 0; x <= width; x++, xx += 2) {
				uint32_t r = r1[x - 1] + r0[x] + r1[x + 1];
				uint32_t g = g1[x - 1] + g0[x] + g1[x + 1];
				uint32_t b = b1[x - 1] + b0[x] + b1[x + 1];
				scrntype_t c1 = RGB_COLOR(lut_rgb_8[r], lut_rgb_8[g], lut_rgb_8[b]);
				scrntype_t c2 = RGB_COLOR(lut_rgb_5[r], lut_rgb_5[g], lut_rgb_5[b]);
				out1[xx] = c1;
				out1[xx + 1] = c2;
				if (t0[x]) {
					out2[xx] = c1;
					out2[xx + 1] = c2;
				}
				else {
					out2[xx] = RGB_COLOR(lut_rgb_3[r], lut_rgb_3[g], lut_rgb_3[b]);
					out2[xx + 1] = c2;
				}
			}
		}
	}
	else {
		for (int y = 0; y < height; y += 2) {
			int yy = y * 2;
			scrntype_t* src = source->get_buffer(y);
			scrntype_t* out1 = dest->get_buffer(yy + 0);
			scrntype_t* out2 = dest->get_buffer(yy + 1);
			scrntype_t* out3 = dest->get_buffer(yy + 2);
			scrntype_t* out4 = dest->get_buffer(yy + 3);
			uint8_t r0[2048], g0[2048], b0[2048], t0[2048];
			uint8_t r1[2048], g1[2048], b1[2048];
			r1[0] = g1[0] = b1[0] = 0;
			r1[width + 1] = g1[width + 1] = b1[width + 1] = 0;
			for (int x = 1; x <= width; x++) {
				scrntype_t c = src[x - 1];
				t0[x] = A_OF_COLOR(c);
				r0[x] = R_OF_COLOR(c);
				g0[x] = G_OF_COLOR(c);
				b0[x] = B_OF_COLOR(c);
				r1[x] = r0[x] >> 3;
				g1[x] = g0[x] >> 3;
				b1[x] = b0[x] >> 3;
			}
			for (int x = 1, xx = 0; x <= width; x++, xx += 2) {
				uint32_t r = r1[x - 1] + r0[x] + r1[x + 1];
				uint32_t g = g1[x - 1] + g0[x] + g1[x + 1];
				uint32_t b = b1[x - 1] + b0[x] + b1[x + 1];
				scrntype_t c1 = RGB_COLOR(lut_rgb_8[r], lut_rgb_8[g], lut_rgb_8[b]);
				scrntype_t c2 = RGB_COLOR(lut_rgb_5[r], lut_rgb_5[g], lut_rgb_5[b]);
				out1[xx] = out2[xx] = out3[xx] = c1;
				out1[xx + 1] = out2[xx + 1] = out3[xx + 1] = c2;
				if (t0[x]) {
					out4[xx] = c1;
					out4[xx + 1] = c2;
				}
				else {
					out4[xx] = RGB_COLOR(lut_rgb_3[r], lut_rgb_3[g], lut_rgb_3[b]);
					out4[xx + 1] = c2;
				}
			}
		}
	}
}
void OSD::apply_rgb_filter_x1_y1(bitmap_t *source, bitmap_t *dest)
{
	int width = source->width;
	int height = source->height;
	if (!screen_skip_line) {
		for (int y = 0; y < height; y++) {
			scrntype_t* src = source->get_buffer(y);
			scrntype_t* out1 = dest->get_buffer(y + 0);
			uint8_t r0[2048], g0[2048], b0[2048];
			uint8_t r1[2048], g1[2048], b1[2048];
			r1[0] = g1[0] = b1[0] = 0;
			r1[width + 1] = g1[width + 1] = b1[width + 1] = 0;
			for (int x = 1; x <= width; x++) {
				scrntype_t c = src[x - 1];
				r0[x] = R_OF_COLOR(c);
				g0[x] = G_OF_COLOR(c);
				b0[x] = B_OF_COLOR(c);
				r1[x] = r0[x] >> 3;
				g1[x] = g0[x] >> 3;
				b1[x] = b0[x] >> 3;
			}
			for (int x = 1; x <= width; x++) {
				uint32_t r = r1[x - 1] + r0[x] + r1[x + 1];
				uint32_t g = g1[x - 1] + g0[x] + g1[x + 1];
				uint32_t b = b1[x - 1] + b0[x] + b1[x + 1];
				out1[x - 1] = RGB_COLOR(lut_rgb_8[r], lut_rgb_8[g], lut_rgb_8[b]);
			}
		}
	}
	else {
		for (int y = 0; y < height; y += 2) {
			scrntype_t* src = source->get_buffer(y);
			scrntype_t* out1 = dest->get_buffer(y + 0);
			scrntype_t* out2 = dest->get_buffer(y + 1);
			uint8_t r0[2048], g0[2048], b0[2048], t0[2048];
			uint8_t r1[2048], g1[2048], b1[2048];
			r1[0] = g1[0] = b1[0] = 0;
			r1[width + 1] = g1[width + 1] = b1[width + 1] = 0;
			for (int x = 1; x <= width; x++) {
				scrntype_t c = src[x - 1];
				t0[x] = A_OF_COLOR(c);
				r0[x] = R_OF_COLOR(c);
				g0[x] = G_OF_COLOR(c);
				b0[x] = B_OF_COLOR(c);
				r1[x] = r0[x] >> 3;
				g1[x] = g0[x] >> 3;
				b1[x] = b0[x] >> 3;
			}
			for (int x = 1; x <= width; x++) {
				uint32_t r = r1[x - 1] + r0[x] + r1[x + 1];
				uint32_t g = g1[x - 1] + g0[x] + g1[x + 1];
				uint32_t b = b1[x - 1] + b0[x] + b1[x + 1];
				out1[x - 1] = RGB_COLOR(lut_rgb_8[r], lut_rgb_8[g], lut_rgb_8[b]);
				if (t0[x]) {
					out2[x - 1] = RGB_COLOR(lut_rgb_8[r], lut_rgb_8[g], lut_rgb_8[b]);
				}
				else {
					out2[x - 1] = RGB_COLOR(lut_rgb_3[r], lut_rgb_3[g], lut_rgb_3[b]);
				}
			}
		}
	}
}

#endif

//#ifdef USE_SCREEN_ROTATE
void OSD::rotate_screen_buffer(bitmap_t *source, bitmap_t *dest)
{
	if(config.rotate_type == 1) {
		// turn right 90deg
		if(source->width == dest->height && source->height == dest->width) {
			for(int y = 0; y < source->height; y++) {
				scrntype_t* source_buffer = source->get_buffer(y);
				int offset = dest->width - y - 1;
				
				for(int x = 0; x < source->width; x++) {
					dest->get_buffer(x)[offset] = source_buffer[x];
				}
			}
		}
	} else if(config.rotate_type == 2) {
		// turn right 180deg
		if(source->width == dest->width && source->height == dest->height) {
			for(int y = 0; y < source->height; y++) {
				scrntype_t* source_buffer = source->get_buffer(y);
				scrntype_t* dest_buffer = dest->get_buffer(dest->height - y - 1);
				int offset = dest->width - 1;
				
				for(int x = 0; x < source->width; x++) {
					dest_buffer[offset - x] = source_buffer[x];
				}
			}
		}
	} else if(config.rotate_type == 3) {
		// turn right 270deg
		if(source->width == dest->height && source->height == dest->width) {
			for(int y = 0; y < source->height; y++) {
				scrntype_t* source_buffer = source->get_buffer(y);
				int offset = dest->height - 1;
				
				for(int x = 0; x < source->width; x++) {
					dest->get_buffer(offset - x)[y] = source_buffer[x];
				}
			}
		}
	}
}
//#endif

void OSD::stretch_screen_buffer(bitmap_t *source, bitmap_t *dest)
{
	if((dest->width % source->width) == 0 && (dest->height % source->height) == 0) {
		// faster than StretchBlt()
		int pow_x = dest->width / source->width;
		int pow_y = dest->height / source->height;
		
		for(int y = 0, yy = 0; y < source->height; y++, yy += pow_y) {
			scrntype_t* source_buffer = source->get_buffer(y);
			scrntype_t* dest_buffer = dest->get_buffer(yy);
			
			if(pow_x != 1) {
				scrntype_t* tmp_buffer = dest_buffer;
				for(int x = 0; x < source->width; x++) {
					scrntype_t c = source_buffer[x];
					for(int px = 0; px < pow_x; px++) {
						tmp_buffer[px] = c;
					}
					tmp_buffer += pow_x;
				}
			} else {
				// about 10% faster than memcpy()
				for(int x = 0; x < source->width; x++) {
					dest_buffer[x] = source_buffer[x];
				}
			}
			if(pow_y != 1) {
				for(int py = 1; py < pow_y; py++) {
					// about 10% faster than memcpy()
					scrntype_t* tmp_buffer = dest->get_buffer(yy + py);
					for(int x = 0; x < dest->width; x++) {
						tmp_buffer[x] = dest_buffer[x];
					}
				}
			}
		}
	} else {
		StretchBlt(dest->hdcDib, 0, 0, dest->width, dest->height, source->hdcDib, 0, 0, source->width, source->height, SRCCOPY);
	}
}

#if defined(_RGB555)
	#define DXGI_FORMAT_TMP DXGI_FORMAT_B5G5R5A1_UNORM
	#define D3DFMT_TMP D3DFMT_X1R5G5B5
#elif defined(_RGB565)
	#define DXGI_FORMAT_TMP DXGI_FORMAT_B5G6R5_UNORM
	#define D3DFMT_TMP D3DFMT_R5G6B5
#elif defined(_RGB888)
	#define DXGI_FORMAT_TMP DXGI_FORMAT_B8G8R8A8_UNORM
	#define D3DFMT_TMP D3DFMT_X8R8G8B8
#endif

#ifdef SUPPORT_D2D1
bool OSD::initialize_d2d1()
{
	release_d2d1();
	
	if(!FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, &pD2d1Factory))) {
		if(host_window_mode && config.show_status_bar) {
			D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
				D2D1_RENDER_TARGET_TYPE_DEFAULT,
				D2D1::PixelFormat(DXGI_FORMAT_TMP, D2D1_ALPHA_MODE_IGNORE),
				0, 0,
				D2D1_RENDER_TARGET_USAGE_NONE,
				D2D1_FEATURE_LEVEL_DEFAULT
			);
			if(!FAILED(pD2d1Factory->CreateDCRenderTarget(&props, &pD2d1DCRenderTarget))) {
				int dest_x = (host_window_width - draw_screen_width) / 2;
				int dest_y = (host_window_height - draw_screen_height) / 2;
				if (!FAILED(pD2d1Factory->CreateDCRenderTarget(&props, &pD2d1DCRenderTarget))) {
					RECT rect = { 0, 0, host_window_width, host_window_height };
					if (!FAILED(pD2d1DCRenderTarget->BindDC(GetDC(main_window_handle), &rect))) {
						return true;
					}
				}
			}
		} else {
			if(!FAILED(pD2d1Factory->CreateHwndRenderTarget(
				D2D1::RenderTargetProperties(),
				D2D1::HwndRenderTargetProperties(main_window_handle, D2D1::SizeU(host_window_width, host_window_height)),
				&pD2d1HwndRenderTarget
			))) {
				return true;
			}
		}
	}
	return false;
}

bool OSD::initialize_d2d1_surface(bitmap_t *buffer)
{
	if(host_window_mode && config.show_status_bar) {
		if(pD2d1DCRenderTarget != NULL) {
			if(!FAILED(pD2d1DCRenderTarget->CreateBitmap(
				D2D1::SizeU(buffer->width, buffer->height),
				D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_TMP, D2D1_ALPHA_MODE_IGNORE)),
				&pD2d1Bitmap
			))) {
				return true;
			}
		}
	} else {
		if(pD2d1HwndRenderTarget != NULL) {
			if(!FAILED(pD2d1HwndRenderTarget->CreateBitmap(
				D2D1::SizeU(buffer->width, buffer->height),
				D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_TMP, D2D1_ALPHA_MODE_IGNORE)),
				&pD2d1Bitmap
			))) {
				return true;
			}
		}
	}
	return false;
}

void OSD::release_d2d1()
{
	release_d2d1_surface();
	
	if(pD2d1DCRenderTarget != NULL) {
		pD2d1DCRenderTarget->Release();
		pD2d1DCRenderTarget = NULL;
	}
	if(pD2d1HwndRenderTarget != NULL) {
		pD2d1HwndRenderTarget->Release();
		pD2d1HwndRenderTarget = NULL;
	}
	if(pD2d1Factory != NULL) {
		pD2d1Factory->Release();
		pD2d1Factory = NULL;
	}
}

void OSD::release_d2d1_surface()
{
	if(pD2d1Bitmap != NULL) {
		pD2d1Bitmap->Release();
		pD2d1Bitmap = NULL;
	}
}

void OSD::copy_to_d2d1_surface(bitmap_t *buffer)
{
	if(reversed_screen_buffer.width != buffer->width || reversed_screen_buffer.height != buffer->height) {
		initialize_screen_buffer(&reversed_screen_buffer, buffer->width, buffer->height, HALFTONE);
	}
	for(int y = 0; y < buffer->height; y++) {
		scrntype_t* source_buffer = buffer->get_buffer(buffer->height - y - 1);
		scrntype_t* dest_buffer = reversed_screen_buffer.get_buffer(y);
		
		for(int x = 0; x < buffer->width; x++) {
			dest_buffer[x] = source_buffer[x];
		}
	}
	pD2d1Bitmap->CopyFromMemory(nullptr, reinterpret_cast< const void* >(reversed_screen_buffer.lpBmp), sizeof(scrntype_t) * reversed_screen_buffer.width);
}

void OSD::update_d2d1_screen(int dest_x, int dest_y)
{
	D2D1_RECT_F rect = { (FLOAT)dest_x, (FLOAT)dest_y, (FLOAT)(dest_x + draw_screen_width), (FLOAT)(dest_y + draw_screen_height) };
	HRESULT hr = 0;
	
	if (host_window_mode && config.show_status_bar) {
		if (pD2d1DCRenderTarget != NULL) {
			pD2d1DCRenderTarget->BeginDraw();
			pD2d1DCRenderTarget->Clear(D2D1::ColorF(D2D1::ColorF::Black));
			pD2d1DCRenderTarget->DrawBitmap(pD2d1Bitmap, &rect, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
			hr = pD2d1DCRenderTarget->EndDraw();
		}
	}
	else {
		if (pD2d1HwndRenderTarget != NULL) {
			pD2d1HwndRenderTarget->BeginDraw();
			pD2d1HwndRenderTarget->Clear(D2D1::ColorF(D2D1::ColorF::Black));
			pD2d1HwndRenderTarget->DrawBitmap(pD2d1Bitmap, &rect, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
			hr = pD2d1HwndRenderTarget->EndDraw();
		}
	}
	if(hr == D2DERR_RECREATE_TARGET) {
		set_host_window_size(-1, -1, host_window_mode);
	}
}
#endif

#ifdef SUPPORT_D3D9
bool OSD::initialize_d3d9()
{
	release_d3d9();
	
	if((lpd3d9 = Direct3DCreate9(D3D_SDK_VERSION)) != NULL) {
		D3DPRESENT_PARAMETERS d3dpp;
		ZeroMemory(&d3dpp, sizeof(d3dpp));
		d3dpp.BackBufferWidth = host_window_width;
		d3dpp.BackBufferHeight = host_window_height;
		d3dpp.BackBufferFormat = D3DFMT_TMP;//D3DFMT_UNKNOWN;
		d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;
		d3dpp.hDeviceWindow = main_window_handle;
		d3dpp.Windowed = TRUE;
		d3dpp.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
		d3dpp.PresentationInterval = config.wait_vsync ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
		
		// create d3d9 device
		HRESULT hr = lpd3d9->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, main_window_handle, D3DCREATE_HARDWARE_VERTEXPROCESSING, &d3dpp, &lpd3d9Device);
		if(hr != D3D_OK) {
			hr = lpd3d9->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, main_window_handle, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &d3dpp, &lpd3d9Device);
			if(hr != D3D_OK) {
				hr = lpd3d9->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_REF, main_window_handle, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &d3dpp, &lpd3d9Device);
			}
		}
		if(hr == D3D_OK) {
			return true;
		}
		MessageBox(main_window_handle, _T("Failed to create a Direct3D9 device"), _T(DEVICE_NAME), MB_OK | MB_ICONWARNING);
		release_d3d9();
	} else {
		MessageBox(main_window_handle, _T("Failed to initialize Direct3D9"), _T(DEVICE_NAME), MB_OK | MB_ICONWARNING);
	}
	return false;
}

bool OSD::initialize_d3d9_surface(bitmap_t *buffer)
{
	release_d3d9_surface();
	
	if(lpd3d9Device != NULL) {
		HRESULT hr = lpd3d9Device->CreateOffscreenPlainSurface(buffer->width, buffer->height, D3DFMT_TMP, D3DPOOL_DEFAULT, &lpd3d9Surface, NULL);
		if(hr == D3D_OK) {
			hr = lpd3d9Device->CreateOffscreenPlainSurface(buffer->width, buffer->height, D3DFMT_TMP, D3DPOOL_SYSTEMMEM, &lpd3d9OffscreenSurface, NULL);
		}
		if(hr == D3D_OK) {
			lpd3d9Device->Clear(0, NULL, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 0, 0), 0.0, 0);
			return true;
		}
		MessageBox(main_window_handle, _T("Failed to create a Direct3D9 offscreen surface"), _T(DEVICE_NAME), MB_OK | MB_ICONWARNING);
		release_d3d9();
	}
	return false;
}

void OSD::release_d3d9()
{
	release_d3d9_surface();
	
	if(lpd3d9Device != NULL) {
		lpd3d9Device->Release();
		lpd3d9Device = NULL;
	}
	if(lpd3d9 != NULL) {
		lpd3d9->Release();
		lpd3d9 = NULL;
	}
}

void OSD::release_d3d9_surface()
{
	if(lpd3d9OffscreenSurface != NULL) {
		lpd3d9OffscreenSurface->Release();
		lpd3d9OffscreenSurface = NULL;
	}
	if(lpd3d9Surface != NULL) {
		lpd3d9Surface->Release();
		lpd3d9Surface = NULL;
	}
}

void OSD::copy_to_d3d9_surface(bitmap_t *buffer)
{
	if(lpd3d9OffscreenSurface != NULL) {
		// lock offscreen surface
		D3DLOCKED_RECT pLockedRect;
		if(lpd3d9OffscreenSurface->LockRect(&pLockedRect, NULL, 0) == D3D_OK) {
			scrntype_t *lpd3d9Buffer = (scrntype_t *)pLockedRect.pBits;
			scrntype_t *out = lpd3d9Buffer;
			for(int y = 0; y < buffer->height; y++) {
				scrntype_t* src = buffer->get_buffer(y);
				for(int i = 0; i < buffer->width; i++) {
					out[i] = src[i];
				}
				out += buffer->width;
			}
			
			// unlock offscreen surface
			lpd3d9Buffer = NULL;
			lpd3d9OffscreenSurface->UnlockRect();
		}
	}
	
}

void OSD::update_d3d9_screen(int dest_x, int dest_y)
{
	LPDIRECT3DSURFACE9 lpd3d9BackSurface = NULL;
	
	if(lpd3d9Device != NULL && lpd3d9Device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &lpd3d9BackSurface) == D3D_OK && lpd3d9BackSurface != NULL) {
		RECT rectSrc = { 0, 0, draw_screen_buffer->width, draw_screen_buffer->height };
		RECT rectDst = { dest_x, dest_y, dest_x + draw_screen_width, dest_y + draw_screen_height };
		RECT rectWin = { 0, 0, host_window_width, host_window_height };
		bool stretch_screen = !(draw_screen_buffer->width == draw_screen_width && draw_screen_buffer->height == draw_screen_height);
		
		lpd3d9Device->UpdateSurface(lpd3d9OffscreenSurface, NULL, lpd3d9Surface, NULL);
		lpd3d9Device->StretchRect(lpd3d9Surface, &rectSrc, lpd3d9BackSurface, &rectDst, stretch_screen ? D3DTEXF_LINEAR : D3DTEXF_POINT);
		lpd3d9BackSurface->Release();
		if(lpd3d9Device->Present(&rectWin, &rectWin, NULL, NULL) == D3DERR_DEVICELOST) d3d9_device_lost = true;
	}
}
#endif

void OSD::capture_screen()
{
#ifdef USE_AVSV99X8NEO
	int disp_mode = (config.asv99x8neo_chip_type != CONFIG_VDP_CHIP_NONE) ? config.asv99x8neo_disp_mode : VDP_DISP_MODE_FM7;
	if (disp_mode == VDP_DISP_MODE_VDP) {
		if (vm_sub_screen_buffer.initialized()) {
			write_bitmap_to_file(&vm_sub_screen_buffer, create_date_file_path(_T("png")));
		}
		return;
	}
	if (disp_mode == VDP_DISP_MODE_COMP_FM7 || disp_mode == VDP_DISP_MODE_COMP_VDP) {
		if (composed_screen_buffer.initialized()) {
			write_bitmap_to_file(&composed_screen_buffer, create_date_file_path(_T("png")));
		}
		return;
	}
#endif
	write_bitmap_to_file(&vm_screen_buffer, create_date_file_path(_T("png")));
#ifdef USE_AVSV99X8NEO
	if (disp_mode == VDP_DISP_MODE_DUAL && vm_sub_screen_buffer.initialized()) {
		_TCHAR sub_path[_MAX_PATH];
		create_date_file_path(sub_path, _MAX_PATH, _T("png"));
		_TCHAR* ext = _tcsrchr(sub_path, _T('.'));
		if (ext != NULL) {
			_tcscpy_s(ext, _MAX_PATH - (ext - sub_path), _T("_sub.png"));
		}
		write_bitmap_to_file(&vm_sub_screen_buffer, sub_path);
	}
#endif
}

static bitmap_t* get_main_record_source_buffer(bitmap_t* vm_buf, bitmap_t* sub_buf, bitmap_t* comp_buf, bool* out_is_dual)
{
	*out_is_dual = false;
#ifdef USE_AVSV99X8NEO
	int disp_mode = (config.asv99x8neo_chip_type != CONFIG_VDP_CHIP_NONE) ? config.asv99x8neo_disp_mode : VDP_DISP_MODE_FM7;
	if (disp_mode == VDP_DISP_MODE_VDP && sub_buf->initialized()) {
		return sub_buf;
	}
	if ((disp_mode == VDP_DISP_MODE_COMP_FM7 || disp_mode == VDP_DISP_MODE_COMP_VDP) && comp_buf->initialized()) {
		return comp_buf;
	}
	if (disp_mode == VDP_DISP_MODE_DUAL && sub_buf->initialized()) {
		*out_is_dual = true;
	}
#endif
	return vm_buf;
}

bool OSD::start_record_video(int fps)
{
	if (fps > 0) {
		rec_video_fps = fps;
		rec_video_run_frames = rec_video_frames = 0;
	}
	bool show_dialog = (fps > 0);
	bool is_dual_rec = false;
#ifdef USE_AVSV99X8NEO
	bitmap_t* main_src = get_main_record_source_buffer(&vm_screen_buffer, &vm_sub_screen_buffer, &composed_screen_buffer, &is_dual_rec);
#else
	bitmap_t* main_src = get_main_record_source_buffer(&vm_screen_buffer, nullptr, nullptr, &is_dual_rec);
#endif

	// initialize vfw
	create_date_file_path(video_file_path, _MAX_PATH, _T("avi"));
	AVIFileInit();
	if (AVIFileOpen(&pAVIFile, video_file_path, OF_WRITE | OF_CREATE, NULL) != AVIERR_OK) {
		return false;
	}
	if (video_screen_buffer.width != main_src->width || video_screen_buffer.height != main_src->height) {
		initialize_screen_buffer(&video_screen_buffer, main_src->width, main_src->height, COLORONCOLOR);
	}

	// stream header
	AVISTREAMINFO strhdr;
	memset(&strhdr, 0, sizeof(strhdr));
	strhdr.fccType = streamtypeVIDEO;	// vids
	strhdr.fccHandler = 0;
	strhdr.dwScale = 1;
	strhdr.dwRate = rec_video_fps;
	strhdr.dwSuggestedBufferSize = video_screen_buffer.lpDib->bmiHeader.biSizeImage;
	SetRect(&strhdr.rcFrame, 0, 0, video_screen_buffer.width, video_screen_buffer.height);
	if (AVIFileCreateStream(pAVIFile, &pAVIStream, &strhdr) != AVIERR_OK) {
		stop_record_video();
		return false;
	}

	// compression
	AVICOMPRESSOPTIONS FAR * pOpts[1];
	pOpts[0] = &AVIOpts;
	if (show_dialog && !AVISaveOptions(main_window_handle, ICMF_CHOOSE_KEYFRAME | ICMF_CHOOSE_DATARATE, 1, &pAVIStream, (LPAVICOMPRESSOPTIONS FAR *)&pOpts)) {
		AVISaveOptionsFree(1, (LPAVICOMPRESSOPTIONS FAR *)&pOpts);
		stop_record_video();
		return false;
	}
	if (AVIMakeCompressedStream(&pAVICompressed, pAVIStream, &AVIOpts, NULL) != AVIERR_OK) {
		stop_record_video();
		return false;
	}
	if (AVIStreamSetFormat(pAVICompressed, 0, &video_screen_buffer.lpDib->bmiHeader, video_screen_buffer.lpDib->bmiHeader.biSize + video_screen_buffer.lpDib->bmiHeader.biClrUsed * sizeof(RGBQUAD)) != AVIERR_OK) {
		stop_record_video();
		return false;
	}
	dwAVIFileSize = 0;
	lAVIFrames = 0;

	hVideoThread = (HANDLE)0;
	rec_video_thread_param.pAVICompressed = pAVICompressed;
	rec_video_thread_param.lpBmp = video_screen_buffer.lpBmp;
	rec_video_thread_param.pbmInfoHeader = &video_screen_buffer.lpDib->bmiHeader;
	rec_video_thread_param.dwAVIFileSize = 0;
	rec_video_thread_param.lAVIFrames = 0;
	rec_video_thread_param.frames = 0;
	rec_video_thread_param.result = 0;

#ifdef USE_AVSV99X8NEO
	if (is_dual_rec) {
		_tcscpy_s(video_sub_file_path, _MAX_PATH, video_file_path);
		_TCHAR* ext = _tcsrchr(video_sub_file_path, _T('.'));
		if (ext != NULL) {
			_tcscpy_s(ext, _MAX_PATH - (ext - video_sub_file_path), _T("_sub.avi"));
		}
		if (AVIFileOpen(&pAVISubFile, video_sub_file_path, OF_WRITE | OF_CREATE, NULL) == AVIERR_OK) {
			if (video_sub_screen_buffer.width != vm_sub_screen_buffer.width || video_sub_screen_buffer.height != vm_sub_screen_buffer.height) {
				initialize_screen_buffer(&video_sub_screen_buffer, vm_sub_screen_buffer.width, vm_sub_screen_buffer.height, COLORONCOLOR);
			}
			AVISTREAMINFO sub_strhdr;
			memset(&sub_strhdr, 0, sizeof(sub_strhdr));
			sub_strhdr.fccType = streamtypeVIDEO;
			sub_strhdr.fccHandler = 0;
			sub_strhdr.dwScale = 1;
			sub_strhdr.dwRate = rec_video_fps;
			sub_strhdr.dwSuggestedBufferSize = video_sub_screen_buffer.lpDib->bmiHeader.biSizeImage;
			SetRect(&sub_strhdr.rcFrame, 0, 0, video_sub_screen_buffer.width, video_sub_screen_buffer.height);
			if (AVIFileCreateStream(pAVISubFile, &pAVISubStream, &sub_strhdr) == AVIERR_OK &&
				AVIMakeCompressedStream(&pAVISubCompressed, pAVISubStream, &AVIOpts, NULL) == AVIERR_OK &&
				AVIStreamSetFormat(pAVISubCompressed, 0, &video_sub_screen_buffer.lpDib->bmiHeader, video_sub_screen_buffer.lpDib->bmiHeader.biSize + video_sub_screen_buffer.lpDib->bmiHeader.biClrUsed * sizeof(RGBQUAD)) == AVIERR_OK) {
				hVideoSubThread = (HANDLE)0;
				rec_video_sub_thread_param.pAVICompressed = pAVISubCompressed;
				rec_video_sub_thread_param.lpBmp = video_sub_screen_buffer.lpBmp;
				rec_video_sub_thread_param.pbmInfoHeader = &video_sub_screen_buffer.lpDib->bmiHeader;
				rec_video_sub_thread_param.dwAVIFileSize = 0;
				rec_video_sub_thread_param.lAVIFrames = 0;
				rec_video_sub_thread_param.frames = 0;
				rec_video_sub_thread_param.result = 0;
			}
		}
	}
#endif

	now_record_video = true;
	return true;
}

void OSD::stop_record_video()
{
	// release thread
	if (hVideoThread != (HANDLE)0) {
		WaitForSingleObject(hVideoThread, INFINITE);
		hVideoThread = (HANDLE)0;
	}
#ifdef USE_AVSV99X8NEO
	if (hVideoSubThread != (HANDLE)0) {
		WaitForSingleObject(hVideoSubThread, INFINITE);
		hVideoSubThread = (HANDLE)0;
	}
	if (pAVISubStream) {
		AVIStreamClose(pAVISubStream);
	}
	if (pAVISubCompressed) {
		AVIStreamClose(pAVISubCompressed);
	}
	if (pAVISubFile) {
		AVIFileClose(pAVISubFile);
	}
	pAVISubStream = NULL;
	pAVISubCompressed = NULL;
	pAVISubFile = NULL;
#endif

	// release vfw
	if (pAVIStream) {
		AVIStreamClose(pAVIStream);
	}
	if (pAVICompressed) {
		AVIStreamClose(pAVICompressed);
	}
	if (pAVIFile) {
		AVIFileClose(pAVIFile);
		AVIFileExit();
	}
	pAVIStream = NULL;
	pAVICompressed = NULL;
	pAVIFile = NULL;

	// repair header
	if (now_record_video) {
		FILE* fp = NULL;
		if ((fp = _tfopen(video_file_path, _T("r+b"))) != NULL) {
			uint8_t buf[4];
			fseek(fp, 0xbc, SEEK_SET);
			if (ftell(fp) == 0xbc) {
				fread(buf, 4, 1, fp);
				fseek(fp, 0x70, SEEK_SET);
				fwrite(buf, 4, 1, fp);
			}
			fclose(fp);
		}
#ifdef USE_AVSV99X8NEO
		if ((fp = _tfopen(video_sub_file_path, _T("r+b"))) != NULL) {
			uint8_t buf[4];
			fseek(fp, 0xbc, SEEK_SET);
			if (ftell(fp) == 0xbc) {
				fread(buf, 4, 1, fp);
				fseek(fp, 0x70, SEEK_SET);
				fwrite(buf, 4, 1, fp);
			}
			fclose(fp);
		}
		video_sub_file_path[0] = _T('\0');
#endif
	}
	now_record_video = false;
}

void OSD::restart_record_video()
{
	bool tmp = now_record_video;
	stop_record_video();
	if(tmp) {
		start_record_video(-1);
	}
}

void OSD::add_extra_frames(int extra_frames)
{
	rec_video_run_frames += extra_frames;
}

unsigned __stdcall rec_video_thread(void *lpx)
{
	volatile rec_video_thread_param_t *p = (rec_video_thread_param_t *)lpx;
	LONG lBytesWritten;
	int result = REC_VIDEO_SUCCESS;
	
	while(p->frames > 0) {
		if(AVIStreamWrite(p->pAVICompressed, p->lAVIFrames++, 1, (LPBYTE)p->lpBmp, p->pbmInfoHeader->biSizeImage, AVIIF_KEYFRAME, NULL, &lBytesWritten) == AVIERR_OK) {
			p->frames--;
			// if avi file size > (2GB - 16MB), create new avi file
			if((p->dwAVIFileSize += lBytesWritten) >= 2130706432) {
				result = REC_VIDEO_FULL;
				break;
			}
		} else {
			result = REC_VIDEO_ERROR;
			break;
		}
	}
	p->result = result;
	_endthreadex(0);
	return 0;
}

int OSD::add_video_frames()
{
	static double frames = 0;
	static int prev_video_fps = -1;
	int counter = 0;
	static double prev_vm_fps = -1;
	double vm_fps = vm->get_frame_rate();
	
	if(prev_video_fps != rec_video_fps || prev_vm_fps != vm_fps) {
		prev_video_fps = rec_video_fps;
		prev_vm_fps = vm_fps;
		frames = vm_fps / rec_video_fps;
	}
	while(rec_video_run_frames > 0) {
		rec_video_run_frames -= frames;
		rec_video_frames += frames;
		counter++;
	}

	if (counter != 0) {
		if (hVideoThread != (HANDLE)0) {
			if (rec_video_thread_param.result == 0) {
				WaitForSingleObject(hVideoThread, INFINITE);
			}
			hVideoThread = (HANDLE)0;

			if (rec_video_thread_param.result == REC_VIDEO_FULL) {
				stop_record_video();
				if (!start_record_video(-1)) {
					return 0;
				}
			}
			else if (rec_video_thread_param.result == REC_VIDEO_ERROR) {
				stop_record_video();
				return 0;
			}
		}
#ifdef USE_AVSV99X8NEO
		if (hVideoSubThread != (HANDLE)0) {
			if (rec_video_sub_thread_param.result == 0) {
				WaitForSingleObject(hVideoSubThread, INFINITE);
			}
			hVideoSubThread = (HANDLE)0;
		}
#endif
		bool is_dual_rec = false;
#ifdef USE_AVSV99X8NEO
		bitmap_t* main_src = get_main_record_source_buffer(&vm_screen_buffer, &vm_sub_screen_buffer, &composed_screen_buffer, &is_dual_rec);
#else
		bitmap_t* main_src = get_main_record_source_buffer(&vm_screen_buffer, nullptr, nullptr, &is_dual_rec);
#endif
		if (main_src->width != video_screen_buffer.width || main_src->height != video_screen_buffer.height) {
			// 録画中に表示モード切替で解像度が変わった場合は録画を安全に再起動
			restart_record_video();
			return 0;
		}
		memcpy(video_screen_buffer.lpBmp, main_src->lpBmp, sizeof(scrntype_t) * main_src->width * main_src->height);

		rec_video_thread_param.frames += counter;
		rec_video_thread_param.result = 0;
		if ((hVideoThread = (HANDLE)_beginthreadex(NULL, 0, rec_video_thread, &rec_video_thread_param, 0, NULL)) == (HANDLE)0) {
			stop_record_video();
			return 0;
		}

#ifdef USE_AVSV99X8NEO
		if (is_dual_rec && pAVISubCompressed != NULL && vm_sub_screen_buffer.initialized()) {
			memcpy(video_sub_screen_buffer.lpBmp, vm_sub_screen_buffer.lpBmp, sizeof(scrntype_t) * vm_sub_screen_buffer.width * vm_sub_screen_buffer.height);
			rec_video_sub_thread_param.frames += counter;
			rec_video_sub_thread_param.result = 0;
			if ((hVideoSubThread = (HANDLE)_beginthreadex(NULL, 0, rec_video_thread, &rec_video_sub_thread_param, 0, NULL)) == (HANDLE)0) {
				stop_record_video();
				return 0;
			}
		}
#endif
	}

	return counter;
}

#ifdef USE_PRINTER
void OSD::create_bitmap(bitmap_t *bitmap, int width, int height)
{
	initialize_screen_buffer(bitmap, width, height, HALFTONE);
}

void OSD::release_bitmap(bitmap_t *bitmap)
{
	release_screen_buffer(bitmap);
}

void OSD::create_font(font_t *font, const _TCHAR *family, int width, int height, int rotate, bool bold, bool italic)
{
	LOGFONT logfont;
	memset(&logfont, 0, sizeof(logfont));
	logfont.lfEscapement = font->rotate = rotate;
	logfont.lfOrientation = 0;
	logfont.lfWeight = (font->bold = bold) ? FW_BOLD : FW_NORMAL;
	logfont.lfItalic = (font->italic = italic) ? TRUE : FALSE;
	logfont.lfUnderline = FALSE;
	logfont.lfStrikeOut = FALSE;
	logfont.lfCharSet = SHIFTJIS_CHARSET;
	logfont.lfOutPrecision = OUT_TT_PRECIS;
	logfont.lfClipPrecision = CLIP_DEFAULT_PRECIS;
	logfont.lfQuality = DEFAULT_QUALITY; 
	logfont.lfPitchAndFamily = FIXED_PITCH | FF_DONTCARE;
	if(_tcsicmp(family, _T("Gothic")) == 0) {
		my_tcscpy_s(logfont.lfFaceName, LF_FACESIZE, _T("MS Gothic"));
		my_tcscpy_s(font->family, 64, _T("Gothic"));
	} if(_tcsicmp(family, _T("PGothic")) == 0) {
		my_tcscpy_s(logfont.lfFaceName, LF_FACESIZE, _T("MS PGothic"));
		my_tcscpy_s(font->family, 64, _T("Gothic"));
	} else if(_tcsicmp(family, _T("Mincho")) == 0) {
		my_tcscpy_s(logfont.lfFaceName, LF_FACESIZE, _T("MS Mincho"));
		my_tcscpy_s(font->family, 64, _T("Mincho"));
	} else if(_tcsicmp(family, _T("PMincho")) == 0) {
		my_tcscpy_s(logfont.lfFaceName, LF_FACESIZE, _T("MS PMincho"));
		my_tcscpy_s(font->family, 64, _T("Mincho"));
	} else {
		my_tcscpy_s(logfont.lfFaceName, LF_FACESIZE, _T("MS Gothic"));
		my_tcscpy_s(font->family, 64, _T("Gothic"));
	}
	logfont.lfHeight = font->height = height;
	logfont.lfWidth = font->width = width;
	font->hFont = CreateFontIndirect(&logfont);
}

void OSD::release_font(font_t *font)
{
	if(font->initialized()) {
		DeleteObject(font->hFont);
		font->hFont = NULL;
	}
}

void OSD::create_pen(pen_t *pen, int width, uint8_t r, uint8_t g, uint8_t b)
{
	pen->hPen = CreatePen(PS_SOLID, (pen->width = width), RGB((pen->r = r), (pen->g = g), (pen->b = b)));
}

void OSD::release_pen(pen_t *pen)
{
	if(pen->initialized()) {
		DeleteObject(pen->hPen);
		pen->hPen = NULL;
	}
}

void OSD::clear_bitmap(bitmap_t *bitmap, uint8_t r, uint8_t g, uint8_t b)
{
	draw_rectangle_to_bitmap(bitmap, 0, 0, bitmap->width, bitmap->height, r, g, b);
}

int OSD::get_text_width(bitmap_t *bitmap, font_t *font, const char *text)
{
	HFONT hFontOld = (HFONT)SelectObject(bitmap->hdcDib, font->hFont);
	SIZE size;
#ifdef _UNICODE
	_TCHAR unicode[1024];
	MultiByteToWideChar(CP_ACP, 0, text, -1, unicode, 1024);
	GetTextExtentPoint32(bitmap->hdcDib, unicode, (int)wcslen(unicode), &size);
#else
	GetTextExtentPoint32(bitmap->hdcDib, text, (int)strlen(text), &size);
#endif
	SelectObject(bitmap->hdcDib, hFontOld);
	return (int)size.cx;
}

void OSD::draw_text_to_bitmap(bitmap_t *bitmap, font_t *font, int x, int y, const char *text, uint8_t r, uint8_t g, uint8_t b)
{
	HFONT hFontOld = (HFONT)SelectObject(bitmap->hdcDib, font->hFont);
	SetBkMode(bitmap->hdcDib, TRANSPARENT);
	SetTextColor(bitmap->hdcDib, RGB(r, g, b));
#ifdef _UNICODE
	_TCHAR unicode[1024];
	MultiByteToWideChar(CP_ACP, 0, text, -1, unicode, 1024);
	ExtTextOut(bitmap->hdcDib, x, y, NULL, NULL, unicode, (UINT)wcslen(unicode), NULL);
#else
	ExtTextOut(bitmap->hdcDib, x, y, NULL, NULL, text, (UINT)strlen(text), NULL);
#endif
	SelectObject(bitmap->hdcDib, hFontOld);
}

void OSD::draw_line_to_bitmap(bitmap_t *bitmap, pen_t *pen, int sx, int sy, int ex, int ey)
{
	HPEN hPenOld = (HPEN)SelectObject(bitmap->hdcDib, pen->hPen);
	MoveToEx(bitmap->hdcDib, sx, sy, NULL);
	LineTo(bitmap->hdcDib, ex, ey);
	SelectObject(bitmap->hdcDib, hPenOld);
}

void OSD::draw_rectangle_to_bitmap(bitmap_t *bitmap, int x, int y, int width, int height, uint8_t r, uint8_t g, uint8_t b)
{
	for(int yy = 0; yy < height; yy++) {
		for(int xx = 0; xx < width; xx++) {
			draw_point_to_bitmap(bitmap, x + xx, y + yy, r, g, b);
		}
	}
}

void OSD::draw_point_to_bitmap(bitmap_t *bitmap, int x, int y, uint8_t r, uint8_t g, uint8_t b)
{
	if(x >= 0 && x < bitmap->width && y >= 0 && y < bitmap->height) {
		scrntype_t *dest = bitmap->get_buffer(y);
		dest[x] = RGB_COLOR(r, g, b);
	}
}

void OSD::stretch_bitmap(bitmap_t *dest, int dest_x, int dest_y, int dest_width, int dest_height, bitmap_t *source, int source_x, int source_y, int source_width, int source_height)
{
	if(dest_width == source_width && dest_height == source_height) {
		BitBlt(dest->hdcDib, dest_x, dest_y, dest_width, dest_height, source->hdcDib, source_x, source_y, SRCCOPY);
	} else {
		StretchBlt(dest->hdcDib, dest_x, dest_y, dest_width, dest_height, source->hdcDib, source_x, source_y, source_width, source_height, SRCCOPY);
	}
}
#endif

bool GetEncoderClsid(const WCHAR* format, CLSID* pClsid)
{
	UINT num = 0, size = 0;
	
	GetImageEncodersSize(&num, &size);
	if(size == 0) {
		return false;
	}
	ImageCodecInfo* pImageCodecInfo = (ImageCodecInfo*)malloc(size);
	if(pImageCodecInfo == NULL) {
		return false;
	}
	GetImageEncoders(num, size, pImageCodecInfo);
	
	for(UINT j = 0; j < num; ++j) {
		if(wcscmp(pImageCodecInfo[j].MimeType, format) == 0) {
			*pClsid = pImageCodecInfo[j].Clsid;
			free(pImageCodecInfo);
			return true;
		}
	}
	free(pImageCodecInfo);
	return false;
}

void OSD::write_bitmap_to_file(bitmap_t *bitmap, const _TCHAR *file_path)
{
	if(check_file_extension(file_path, _T(".bmp"))) {
		// save as bmp file
		BITMAPFILEHEADER bmFileHeader = { (WORD)(TEXT('B') | TEXT('M') << 8) };
		bmFileHeader.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
		bmFileHeader.bfSize = bmFileHeader.bfOffBits + bitmap->lpDib->bmiHeader.biSizeImage;
		
		DWORD dwSize;
		HANDLE hFile = CreateFile(file_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
		WriteFile(hFile, &bmFileHeader, sizeof(BITMAPFILEHEADER), &dwSize, NULL);
		WriteFile(hFile, bitmap->lpDib, sizeof(BITMAPINFOHEADER), &dwSize, NULL);
		WriteFile(hFile, bitmap->lpBmp, bitmap->lpDib->bmiHeader.biSizeImage, &dwSize, NULL);
		CloseHandle(hFile);
	} else if(check_file_extension(file_path, _T(".png"))) {
		// save as png file
		CLSID encoderClsid;
		if(GetEncoderClsid(L"image/png", &encoderClsid)) {
			Bitmap image(bitmap->hBmp, (HPALETTE)GetStockObject(DEFAULT_PALETTE));
#ifdef _UNICODE
			image.Save(file_path, &encoderClsid, NULL);
#else
			WCHAR wszFilePath[_MAX_PATH];
			MultiByteToWideChar(CP_ACP, 0, file_path, -1, wszFilePath, _MAX_PATH);
			image.Save(wszFilePath, &encoderClsid, NULL);
#endif
		}
	}
}

#ifdef USE_AVSV99X8NEO
void OSD::update_sub_vdp_window_size()
{
	if (sub_window_handle == NULL) return;

	double power = get_window_mode_power(config.window_mode);
	// 1:1時は 512x424、4:3時は 640x480
	int base_w = (config.window_stretch_type == 0) ? SUB_SCREEN_WIDTH : 640;
	int base_h = (config.window_stretch_type == 0) ? SUB_SCREEN_HEIGHT : 480;
	int w = (int)(base_w * power);
	int h = (int)(base_h * power);

	if (config.rotate_type == 1 || config.rotate_type == 3) {
		int tmp = w;
		w = h;
		h = tmp;
	}

	RECT rc = { 0, 0, w, h };
	DWORD style = (DWORD)GetWindowLong(sub_window_handle, GWL_STYLE);
	AdjustWindowRect(&rc, style, FALSE);

	SetWindowPos(sub_window_handle, NULL, 0, 0, rc.right - rc.left, rc.bottom - rc.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	update_sub_vdp_window_position();
}

void OSD::update_sub_vdp_window_position(const RECT* parent_rect)
{
	if (sub_window_handle == NULL) return;

	bool should_show = (host_window_mode &&
		(config.asv99x8neo_chip_type != CONFIG_VDP_CHIP_NONE) &&
		config.asv99x8neo_disp_mode == VDP_DISP_MODE_DUAL &&
		main_window_handle != NULL &&
		!IsIconic(main_window_handle));

	if (!should_show) {
		if (IsWindowVisible(sub_window_handle)) {
			ShowWindow(sub_window_handle, SW_HIDE);
		}
		return;
	}

	update_sub_vdp_window_pos(sub_window_handle, main_window_handle, config.asv99x8neo_sub_pos, parent_rect);

	if (!IsWindowVisible(sub_window_handle)) {
		ShowWindow(sub_window_handle, SW_SHOWNOACTIVATE);
	}
}
#endif
