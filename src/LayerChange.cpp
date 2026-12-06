//----------------------------------------------------------------------------------
//	LayerChange.aux2 - 選択オブジェクトを同一レイヤーに統合する汎用プラグイン
//	AviUtl ExEdit2 (AviUtl2) 用 / 汎用プラグイン (.aux2)
//
//	レイヤー編集で複数オブジェクトを選択 → 右クリック → 「選択オブジェクトを
//	同一レイヤーに統合...」で、選択中のオブジェクトを 1 つのレイヤーへまとめます。
//	「詰めて配置」を選ぶと、開始フレームから隙間なく順番に並べ直します。
//----------------------------------------------------------------------------------
#include <windows.h>
#include <algorithm>
#include <climits>
#include <cstdio>
#include <string>
#include <vector>

#include "plugin2.h"
#include "logger2.h"
#include "config2.h"
#include "resource.h"

// 自前ウィンドウへ処理を投げるためのメッセージ
#define WM_LC_START (WM_APP + 0x120)

// ウィンドウクラス名
#define LC_WINDOW_CLASS L"AviUtl2.LayerChange.Hidden"

// レイヤー番号の上限 (UI 表示は 1 始まり)
static const int kMaxLayer = 1000;

static HINSTANCE     g_hinst  = nullptr;
static EDIT_HANDLE*  g_edit   = nullptr;
static LOG_HANDLE*   g_logger = nullptr;
static CONFIG_HANDLE* g_config = nullptr;
static HWND          g_hwnd   = nullptr;

//----------------------------------------------------------------------------------
//	1 回分の処理内容と結果
//----------------------------------------------------------------------------------
struct Job {
	int  target_layer;	// 移動先レイヤー (0 始まり)
	int  base_frame;	// 詰めて配置する際の開始フレーム
	bool pack;			// true: 詰めて配置 / false: 位置を維持
	int  moved;			// 移動できた数
	int  skipped;		// 移動できなかった数
	int  total;			// 選択されていた数
	bool executed;		// 編集処理が走ったか
};

// 処理対象のオブジェクト
struct Item {
	OBJECT_HANDLE h;
	int layer;
	int start;
	int end;
	int dest;		// 移動先フレーム
	bool planned;	// 移動先が確保できたか
};

static LPCWSTR tr(LPCWSTR text) {
	return g_config ? g_config->translate(g_config, text) : text;
}

//----------------------------------------------------------------------------------
//	占有状況の判定
//----------------------------------------------------------------------------------
static bool overlaps(const std::vector<Item>& occ, int pos, int len) {
	for (const auto& o : occ) {
		if (o.start < pos + len && o.end >= pos) return true;
	}
	return false;
}

// from 以降で len フレームの空きがある最初の位置を返す
static int find_slot(const std::vector<Item>& occ, int from, int len) {
	int pos = from;
	for (int guard = 0; guard < 100000; ++guard) {
		bool hit = false;
		for (const auto& o : occ) {
			if (o.start < pos + len && o.end >= pos) {
				pos = o.end + 1;
				hit = true;
				break;
			}
		}
		if (!hit) return pos;
	}
	return pos;
}

//----------------------------------------------------------------------------------
//	本体の編集処理 (編集ロック中に呼ばれる)
//----------------------------------------------------------------------------------
static void do_move(void* param, EDIT_SECTION* edit) {
	Job* job = static_cast<Job*>(param);
	job->executed = true;
	job->moved = 0;
	job->skipped = 0;

	int num = edit->get_selected_object_num();
	std::vector<Item> items;
	std::vector<OBJECT_HANDLE> selected;

	for (int i = 0; i < num; ++i) {
		OBJECT_HANDLE h = edit->get_selected_object(i);
		if (!h) continue;
		OBJECT_LAYER_FRAME lf = edit->get_object_layer_frame(h);
		items.push_back({h, lf.layer, lf.start, lf.end, lf.start, false});
		selected.push_back(h);
	}
	job->total = static_cast<int>(items.size());
	if (items.empty()) return;

	// 表示順 (開始フレーム → レイヤー) を基準に並べる
	std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
		if (a.start != b.start) return a.start < b.start;
		return a.layer < b.layer;
	});

	// 移動先レイヤーの占有状況を集める (選択中のオブジェクトは除外)
	std::vector<Item> occ;
	int f = 0;
	for (int guard = 0; guard < 100000; ++guard) {
		OBJECT_HANDLE o = edit->find_object(job->target_layer, f);
		if (!o) break;
		OBJECT_LAYER_FRAME lf = edit->get_object_layer_frame(o);
		if (lf.layer != job->target_layer) break;
		if (std::find(selected.begin(), selected.end(), o) == selected.end()) {
			occ.push_back({o, lf.layer, lf.start, lf.end, lf.start, false});
		}
		if (lf.end < f) break;	// 無限ループ防止
		f = lf.end + 1;
	}

	// 移動先を決める
	int cursor = job->base_frame;
	for (auto& it : items) {
		int len = it.end - it.start + 1;
		if (len < 1) len = 1;

		if (job->pack) {
			int pos = find_slot(occ, cursor, len);
			it.dest = pos;
			it.planned = true;
			occ.push_back({nullptr, job->target_layer, pos, pos + len - 1, pos, false});
			cursor = pos + len;
		} else {
			if (!overlaps(occ, it.start, len)) {
				it.dest = it.start;
				it.planned = true;
				occ.push_back({nullptr, job->target_layer, it.start, it.end, it.start, false});
			}
		}
	}

	// 実際に移動する (他の選択オブジェクトが退くのを待つため数回リトライ)
	std::vector<int> pending;
	for (int i = 0; i < static_cast<int>(items.size()); ++i) {
		Item& it = items[i];
		if (!it.planned) { job->skipped++; continue; }
		if (it.layer == job->target_layer && it.dest == it.start) { job->moved++; continue; }
		pending.push_back(i);
	}

	size_t last_size = static_cast<size_t>(-1);
	while (!pending.empty() && pending.size() != last_size) {
		last_size = pending.size();
		std::vector<int> next;
		for (int idx : pending) {
			Item& it = items[idx];
			if (edit->move_object(it.h, job->target_layer, it.dest)) {
				job->moved++;
			} else {
				next.push_back(idx);
			}
		}
		pending.swap(next);
	}
	job->skipped += static_cast<int>(pending.size());

	if (job->pack && job->moved > 0) {
		edit->set_cursor_layer_frame(job->target_layer, job->base_frame);
	}

	if (g_logger) {
		wchar_t buf[128];
		swprintf_s(buf, L"LayerChange: layer=%d moved=%d skipped=%d",
			job->target_layer + 1, job->moved, job->skipped);
		g_logger->log(g_logger, buf);
	}
}

//----------------------------------------------------------------------------------
//	設定ダイアログ
//----------------------------------------------------------------------------------
static INT_PTR CALLBACK dlg_proc(HWND hdlg, UINT msg, WPARAM wp, LPARAM lp) {
	static Job* job = nullptr;
	static HFONT hfont = nullptr;

	switch (msg) {
	case WM_INITDIALOG: {
		job = reinterpret_cast<Job*>(lp);
		if (!job) return FALSE;

		SetWindowTextW(hdlg, tr(L"レイヤー統合"));

		// アプリのコントロールフォントを適用
		if (g_config) {
			FONT_INFO* fi = g_config->get_font_info(g_config, "Control");
			if (fi && fi->name) {
				if (hfont) { DeleteObject(hfont); hfont = nullptr; }
				hfont = CreateFontW(
					-(int)fi->size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
					DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
					CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, fi->name);
				if (hfont) {
					EnumChildWindows(hdlg,
						[](HWND child, LPARAM p) -> BOOL {
							SendMessageW(child, WM_SETFONT, (WPARAM)p, TRUE);
							return TRUE;
						}, (LPARAM)hfont);
				}
			}
		}

		SetDlgItemTextW(hdlg, IDC_STATIC_LAYER, tr(L"移動先レイヤー:"));
		SetDlgItemTextW(hdlg, IDC_STATIC_FRAME, tr(L"開始フレーム:"));
		SetDlgItemTextW(hdlg, IDC_STATIC_MODE, tr(L"配置方法"));
		SetDlgItemTextW(hdlg, IDC_RADIO_PACK, tr(L"詰めて配置（隙間なく順番に並べる）"));
		SetDlgItemTextW(hdlg, IDC_RADIO_KEEP, tr(L"位置を維持（重なる場合はスキップ）"));
		SetDlgItemTextW(hdlg, IDOK, tr(L"OK"));
		SetDlgItemTextW(hdlg, IDCANCEL, tr(L"キャンセル"));

		wchar_t buf[32];
		swprintf_s(buf, L"%d", job->target_layer + 1);
		SetDlgItemTextW(hdlg, IDC_EDIT_LAYER, buf);
		swprintf_s(buf, L"%d", job->base_frame);
		SetDlgItemTextW(hdlg, IDC_EDIT_FRAME, buf);

		CheckRadioButton(hdlg, IDC_RADIO_PACK, IDC_RADIO_KEEP,
			job->pack ? IDC_RADIO_PACK : IDC_RADIO_KEEP);

		SendDlgItemMessageW(hdlg, IDC_EDIT_LAYER, EM_SETSEL, 0, (LPARAM)-1);
		SetFocus(GetDlgItem(hdlg, IDC_EDIT_LAYER));
		return FALSE;
	}

	case WM_COMMAND:
		switch (LOWORD(wp)) {
		case IDOK: {
			BOOL ok_layer = FALSE, ok_frame = FALSE;
			UINT layer = GetDlgItemInt(hdlg, IDC_EDIT_LAYER, &ok_layer, FALSE);
			UINT frame = GetDlgItemInt(hdlg, IDC_EDIT_FRAME, &ok_frame, FALSE);

			if (!ok_layer || layer < 1) {
				MessageBoxW(hdlg, tr(L"レイヤー番号が正しくありません。"),
					tr(L"レイヤー統合"), MB_ICONWARNING);
				SetFocus(GetDlgItem(hdlg, IDC_EDIT_LAYER));
				return TRUE;
			}
			if (layer > (UINT)kMaxLayer) layer = kMaxLayer;
			if (!ok_frame) frame = 0;

			job->target_layer = static_cast<int>(layer) - 1;
			job->base_frame = static_cast<int>(frame);
			job->pack = IsDlgButtonChecked(hdlg, IDC_RADIO_PACK) == BST_CHECKED;
			EndDialog(hdlg, IDOK);
			return TRUE;
		}
		case IDCANCEL:
			EndDialog(hdlg, IDCANCEL);
			return TRUE;
		}
		break;
	}
	return FALSE;
}

//----------------------------------------------------------------------------------
//	隠しウィンドウ (メニューから呼ばれた処理を編集ロック外で実行する)
//----------------------------------------------------------------------------------
static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
	if (msg == WM_LC_START) {
		Job* job = reinterpret_cast<Job*>(lp);
		INT_PTR result = DialogBoxParamW(g_hinst, MAKEINTRESOURCEW(IDD_LAYERCHANGE),
			hwnd, dlg_proc, (LPARAM)job);

		if (result == IDOK && g_edit) {
			if (!g_edit->call_edit_section_param(job, do_move)) {
				MessageBoxW(nullptr, tr(L"編集中のため実行できませんでした。"),
					tr(L"レイヤー統合"), MB_ICONWARNING);
			} else if (job->moved > 0 || job->skipped > 0) {
				wchar_t buf[256];
				std::wstring text;

				swprintf_s(buf, tr(L"レイヤー %d に %d 個のオブジェクトを移動しました。"),
					job->target_layer + 1, job->moved);
				text = buf;
				if (job->skipped > 0) {
					// 改行はコード側で足す (言語ファイルのキーに改行を入れないため)
					swprintf_s(buf, tr(L"%d 個は重なるため移動できませんでした。"),
						job->skipped);
					text += L"\n";
					text += buf;
				}
				MessageBoxW(hwnd, text.c_str(), tr(L"レイヤー統合"), MB_ICONINFORMATION);
			}
		}
		delete job;
		return 0;
	}
	return DefWindowProcW(hwnd, msg, wp, lp);
}

//----------------------------------------------------------------------------------
//	オブジェクトメニュー (レイヤー編集でオブジェクト選択時の右クリック)
//----------------------------------------------------------------------------------
static void on_object_menu(EDIT_SECTION* edit) {
	int num = edit->get_selected_object_num();
	if (num <= 0) return;

	Job* job = new Job{};
	job->pack = true;
	job->base_frame = 0;

	int min_start = INT_MAX;
	int min_layer = INT_MAX;
	for (int i = 0; i < num; ++i) {
		OBJECT_HANDLE h = edit->get_selected_object(i);
		if (!h) continue;
		OBJECT_LAYER_FRAME lf = edit->get_object_layer_frame(h);
		if (lf.start < min_start) min_start = lf.start;
		if (lf.layer < min_layer) min_layer = lf.layer;
	}
	if (min_start != INT_MAX) job->base_frame = min_start;
	job->target_layer = (min_layer != INT_MAX) ? min_layer
		: (edit->info ? edit->info->layer : 0);

	if (!PostMessageW(g_hwnd, WM_LC_START, 0, (LPARAM)job)) {
		delete job;
	}
}

//----------------------------------------------------------------------------------
//	プラグイン情報
//----------------------------------------------------------------------------------
static COMMON_PLUGIN_TABLE common_plugin_table = {
	L"LayerChange",
	L"LayerChange version 2.00 - 選択オブジェクトを同一レイヤーに統合",
};

//----------------------------------------------------------------------------------
//	DLL エントリ
//----------------------------------------------------------------------------------
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
	if (reason == DLL_PROCESS_ATTACH) {
		g_hinst = reinterpret_cast<HINSTANCE>(module);
	}
	return TRUE;
}

EXTERN_C __declspec(dllexport) DWORD RequiredVersion() {
	return 2000000;
}

EXTERN_C __declspec(dllexport) void InitializeLogger(LOG_HANDLE* handle) {
	g_logger = handle;
}

EXTERN_C __declspec(dllexport) void InitializeConfig(CONFIG_HANDLE* handle) {
	g_config = handle;
}

EXTERN_C __declspec(dllexport) bool InitializePlugin(DWORD version) {
	(void)version;
	return true;
}

EXTERN_C __declspec(dllexport) void UninitializePlugin() {
	if (g_hwnd) {
		DestroyWindow(g_hwnd);
		g_hwnd = nullptr;
	}
}

EXTERN_C __declspec(dllexport) COMMON_PLUGIN_TABLE* GetCommonPluginTable(void) {
	return &common_plugin_table;
}

EXTERN_C __declspec(dllexport) void RegisterPlugin(HOST_APP_TABLE* host) {
	g_edit = host->create_edit_handle();

	WNDCLASSEXW wcex = {};
	wcex.cbSize = sizeof(WNDCLASSEXW);
	wcex.lpszClassName = LC_WINDOW_CLASS;
	wcex.lpfnWndProc = wnd_proc;
	wcex.hInstance = g_hinst;
	if (!RegisterClassExW(&wcex)) return;

	HWND owner = g_edit ? g_edit->get_host_app_window() : nullptr;
	g_hwnd = CreateWindowExW(0, LC_WINDOW_CLASS, L"LayerChange", WS_POPUP,
		0, 0, 0, 0, owner, nullptr, g_hinst, nullptr);
	if (!g_hwnd) {
		if (g_logger) g_logger->error(g_logger, L"LayerChange: ウィンドウ作成に失敗しました");
		return;
	}

	host->register_object_menu(tr(L"選択オブジェクトを同一レイヤーに統合..."),
		on_object_menu);

	if (g_logger) g_logger->log(g_logger, L"LayerChange: オブジェクトメニューを登録しました");
}
