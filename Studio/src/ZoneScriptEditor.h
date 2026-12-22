#pragma once

#include "../../Runtime/src/RuntimeScriptRuntime.h"
#include "renegade/bridge/ProjectDocumentTransaction.h"
#include "renegade/bridge/ScriptMetadataService.h"
#include "renegade/bridge/ZoneService.h"
#include <filesystem>
#include <fstream>
#include <windows.h>
#include <richedit.h>
#include <commdlg.h>
#include <richole.h>
#include <tom.h>
#include "LuaSyntax.h"

namespace renegade::studio
{
    // A window owns one project's source, even if the main Studio changes level.
    class ZoneScriptEditor
    {
        HWND window_ = nullptr, code_ = nullptr, status_ = nullptr;
        WNDPROC nativeEdit_ = nullptr;
        std::string root_, relative_, original_;
        bridge::ScriptAttachment attachment_;
        bridge::zones::Definition zone_;
        std::function<void()> refreshed_;
        bool enter_ = true;
        std::filesystem::file_time_type observed_{};
        HBRUSH background_ = CreateSolidBrush(panel);
        HBRUSH sourceBackground_ = CreateSolidBrush(canvas);
        HFONT font_ = CreateFontW(-16,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,FIXED_PITCH,L"Consolas");

        static std::wstring Wide(const std::string& s)
        {
            if (s.empty()) return {};
            int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
            std::wstring w(size, 0);
            if (size) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), w.data(), size);
            return w;
        }
        static std::string Utf8(const std::wstring& w)
        {
            if (w.empty()) return {};
            int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
            std::string s(size, 0);
            if (size) WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w.data(), int(w.size()), s.data(), size, nullptr, nullptr);
            return s;
        }
        std::filesystem::path Path() const { return std::filesystem::u8path(root_) / std::filesystem::u8path(relative_); }
        bool Read(std::string& value, std::string& error) const
        {
            if (!bridge::ValidateProjectScriptSource(root_, relative_, error)) return false;
            std::ifstream input(Path(), std::ios::binary);
            if (!input) { error = "Could not read the project script."; return false; }
            value.assign(std::istreambuf_iterator<char>(input), {});
            if (input.bad() || value.size() > bridge::MaximumScriptSourceBytes ||
                value.find('\0') != std::string::npos || (!value.empty() && Wide(value).empty()))
            {
                error = "Cannot open this file as a UTF-8 project script.";
                return false;
            }
            return true;
        }
        static constexpr COLORREF ink = RGB(244,244,244), dim = RGB(178,178,176),
            panel = RGB(35,35,40), canvas = RGB(22,22,25), field = RGB(26,26,30),
            accent = RGB(234,116,49), border = RGB(65,65,73);
        enum { Save = 1, Enter, Exit, Check, Find, Previous, Next, Line, Go, Source, Message };
        HFONT ui_ = CreateFontW(-15,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        HFONT heading_ = CreateFontW(-17,0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
        WNDPROC fieldProc_ = nullptr;
        bool zonePreview_ = true, colouring_ = false, bom_ = false, crlf_ = false;
        RECT page_{};
        HWND Item(int id) const { return GetDlgItem(window_, id); }
        bool Modified() const { return SendMessageW(code_, EM_GETMODIFY, 0, 0) != 0; }

        std::wstring Text() const
        {
            GETTEXTLENGTHEX length{GTL_PRECISE | GTL_NUMCHARS, 1200};
            auto count = SendMessageW(code_, EM_GETTEXTLENGTHEX, WPARAM(&length), 0);
            if (count <= 0) return {};
            std::wstring text(size_t(count) + 1, 0);
            GETTEXTEX request{DWORD(text.size()*sizeof(wchar_t)), GT_DEFAULT, 1200};
            text.resize(SendMessageW(code_, EM_GETTEXTEX, WPARAM(&request), LPARAM(text.data())));
            return text;
        }

        // Apply formatting through independent TOM ranges, never the user's
        // selection. Suspend recording so one Undo still undoes the last edit.
        void ColourSource()
        {
            const auto text = Text();
            IRichEditOle* ole = nullptr;
            if (!SendMessageW(code_, EM_GETOLEINTERFACE, 0, LPARAM(&ole))) return;
            ITextDocument* doc = nullptr;
            ole->QueryInterface(__uuidof(ITextDocument), reinterpret_cast<void**>(&doc));
            ole->Release();
            if (!doc) return;
            if (SUCCEEDED(doc->Undo(tomSuspend, nullptr)))
            {
                const bool dirty = Modified();
                colouring_ = true;
                SendMessageW(code_, WM_SETREDRAW, FALSE, 0);
                const auto colour = [&](size_t begin, size_t end, COLORREF rgb) {
                    ITextRange* range = nullptr;
                    if (SUCCEEDED(doc->Range(long(begin), long(end), &range)))
                    {
                        ITextFont* font = nullptr;
                        if (SUCCEEDED(range->GetFont(&font)))
                        {
                            font->SetForeColor(rgb);
                            font->Release();
                        }
                        range->Release();
                    }
                };
                if (!text.empty()) colour(0, text.size(), ink);
                // Keep large generated scripts editable without thousands of COM calls.
                if (text.size() <= 65536)
                    lua_source::Scan(text, [&](size_t start, size_t end, lua_source::Token token) {
                        using Kind = lua_source::Token;
                        colour(start, end, token == Kind::Keyword ? RGB(255,151,85) :
                            token == Kind::Value ? RGB(198,168,250) :
                            token == Kind::Comment ? RGB(143,162,151) :
                            token == Kind::String ? RGB(187,213,139) : RGB(119,197,226));
                    });
                doc->Undo(tomResume, nullptr);
                SendMessageW(code_, EM_SETMODIFY, dirty, 0);
                SendMessageW(code_, WM_SETREDRAW, TRUE, 0);
                InvalidateRect(code_, nullptr, TRUE);
                colouring_ = false;
            }
            doc->Release();
        }

        void DisplaySource()
        {
            bom_ = original_.compare(0, 3, "\xef\xbb\xbf") == 0;
            crlf_ = original_.find("\r\n") != std::string::npos;
            auto text = Wide(original_.substr(bom_ ? 3 : 0));
            SETTEXTEX plain{ST_DEFAULT, 1200};
            SendMessageW(code_, EM_SETTEXTEX, WPARAM(&plain), LPARAM(text.c_str()));
            KillTimer(window_, 2);
            ColourSource();
            SendMessageW(code_, EM_EMPTYUNDOBUFFER, 0, 0);
            SendMessageW(code_, EM_SETMODIFY, FALSE, 0);
            InvalidateRect(window_, nullptr, FALSE);
        }
        void Locate(bool previous)
        {
            wchar_t term[257]{};
            GetWindowTextW(Item(Find), term, 257);
            if (!*term) { SetFocus(Item(Find)); Status("Type some text to find in this file."); return; }
            CHARRANGE selection{};
            SendMessageW(code_, EM_EXGETSEL, 0, LPARAM(&selection));
            FINDTEXTEXW match{{previous ? selection.cpMin : selection.cpMax, previous ? 0L : -1L}, term};
            const auto find = [&] {
                return SendMessageW(code_, EM_FINDTEXTEXW, previous ? 0 : FR_DOWN, LPARAM(&match)) >= 0;
            };
            if (!find())
            {
                match.chrg.cpMin = previous ? LONG(Text().size()) : 0;
                if (!find()) { Status("No matching text in this file."); return; }
            }
            SendMessageW(code_, EM_EXSETSEL, 0, LPARAM(&match.chrgText));
            SendMessageW(code_, EM_SCROLLCARET, 0, 0);
            SetFocus(code_);
            Status("Match selected. F3 finds the next one. Shift+F3 goes back.");
        }

        void Jump()
        {
            const UINT n = GetDlgItemInt(window_, Line, nullptr, FALSE);
            if (!n || n > UINT(SendMessageW(code_, EM_GETLINECOUNT, 0, 0)))
            {
                Status("Enter a line number in this file.");
                SetFocus(Item(Line));
                return;
            }
            const auto start = SendMessageW(code_, EM_LINEINDEX, n-1, 0);
            SendMessageW(code_, EM_SETSEL, start, start);
            SendMessageW(code_, EM_SCROLLCARET, 0, 0);
            SetFocus(code_);
        }

        void Layout(int width, int height)
        {
            if (width < 100 || height < 100) return;
            MoveWindow(Item(Save), width-139, 9, 121, 32, TRUE);
            MoveWindow(Item(Check), width-269, 9, 120, 32, TRUE);
            MoveWindow(Item(Find), 67, 63, 188, 21, TRUE);
            MoveWindow(Item(Previous), 268, 57, 58, 31, TRUE);
            MoveWindow(Item(Next), 332, 57, 58, 31, TRUE);
            MoveWindow(Item(Line), 450, 63, 54, 21, TRUE);
            MoveWindow(Item(Go), 517, 57, 48, 31, TRUE);
            if (zonePreview_)
            {
                MoveWindow(Item(Enter), width-266, 57, 121, 31, TRUE);
                MoveWindow(Item(Exit), width-139, 57, 121, 31, TRUE);
            }
            page_ = {68, 108, width-12, height-82};
            MoveWindow(code_, page_.left, page_.top, page_.right-page_.left, page_.bottom-page_.top, TRUE);
            MoveWindow(status_, 24, height-64, width-45, 36, TRUE);
            InvalidateRect(window_, nullptr, FALSE);
        }

        static void Fill(HDC dc, RECT rect, COLORREF colour)
        {
            SetDCBrushColor(dc, colour);
            FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        }
        static void PaintText(HDC dc, RECT rect, HFONT font, COLORREF colour,
                              const std::wstring& text, UINT align = DT_LEFT)
        {
            auto old = SelectObject(dc, font);
            SetTextColor(dc, colour);
            SetBkMode(dc, TRANSPARENT);
            DrawTextW(dc, text.c_str(), -1, &rect, DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS|align);
            SelectObject(dc, old);
        }
        void Button(const DRAWITEMSTRUCT& b)
        {
            const bool pressed = (b.itemState & ODS_SELECTED) != 0;
            const bool active = b.CtlID == Save || (b.itemState & ODS_FOCUS);
            RECT rect = b.rcItem;
            Fill(b.hDC, rect, active ? accent : border);
            InflateRect(&rect, -1, -1);
            Fill(b.hDC, rect, pressed ? border : active ? RGB(65,43,32) : RGB(43,43,49));
            wchar_t text[64]{};
            GetWindowTextW(b.hwndItem, text, 64);
            PaintText(b.hDC, rect, ui_, ink, text, DT_CENTER);
        }
        void Draw(HDC dc)
        {
            RECT r{};
            GetClientRect(window_, &r);
            const LONG w = r.right, h = r.bottom;
            Fill(dc, r, panel);
            Fill(dc, {0,0,w,49}, field);
            Fill(dc, {16,15,19,35}, accent);
            PaintText(dc, {29,0,145,49}, heading_, ink, L"Script Editor");
            PaintText(dc, {151,0,w-283,49}, ui_, Modified() ? accent : dim,
                Wide(relative_) + (Modified() ? L"   *   Unsaved" : L""));
            PaintText(dc, {17,49,57,96}, ui_, dim, L"Find");
            PaintText(dc, {405,49,444,96}, ui_, dim, L"Line");
            for (RECT box : {RECT{60,57,261,88}, RECT{443,57,510,88}})
            {
                Fill(dc, box, border);
                InflateRect(&box,-1,-1);
                Fill(dc, box, canvas);
            }
            Fill(dc, {0,97,w,h-73}, canvas);
            Fill(dc, {0,97,55,h-73}, field);
            CHARRANGE caret{};
            SendMessageW(code_, EM_EXGETSEL, 0, LPARAM(&caret));
            const LONG current = LONG(SendMessageW(code_, EM_EXLINEFROMCHAR, 0, caret.cpMin));
            const auto column = caret.cpMin - SendMessageW(code_, EM_LINEINDEX, current, 0) + 1;
            const auto lines = SendMessageW(code_, EM_GETLINECOUNT, 0, 0);
            for (LONG i = LONG(SendMessageW(code_, EM_GETFIRSTVISIBLELINE,0,0)); i < lines; ++i)
            {
                POINTL xy{};
                const auto index = SendMessageW(code_, EM_LINEINDEX, i, 0);
                if (index < 0) break;
                SendMessageW(code_, EM_POSFROMCHAR, WPARAM(&xy), index);
                const LONG top = page_.top + xy.y;
                if (top >= page_.bottom) break;
                if (top < page_.top-1) continue;
                PaintText(dc,{0,top,43,top+19},font_,i == current ? accent : RGB(138,141,154),
                    std::to_wstring(i+1),DT_RIGHT);
            }
            Fill(dc,{12,h-62,15,h-45},accent);
            Fill(dc,{0,h-28,w,h},field);
            const auto role = attachment_.presentation;
            const auto kind = zonePreview_ ? L"Zone script" :
                role == bridge::ScriptPresentation::Action ? L"Entity action" :
                role == bridge::ScriptPresentation::GlobalScript ? L"Global script" : L"Entity script";
            PaintText(dc,{16,h-28,265,h},ui_,dim, std::wstring(L"Lua     /     ")+kind+L"     /     UTF-8");
            PaintText(dc,{265,h-28,w-183,h},ui_,dim,L"Ctrl+F   Find       Ctrl+G   Go to line       Ctrl+Enter   Check",DT_CENTER);
            PaintText(dc,{w-180,h-28,w-18,h},ui_,ink,L"Ln " + std::to_wstring(current+1) +
                L"     Col " + std::to_wstring(column),DT_RIGHT);
        }

        void CheckExternalSave()
        {
            std::error_code ec;
            const auto timestamp = std::filesystem::last_write_time(Path(),ec);
            if (ec || timestamp == observed_) return;
            observed_ = timestamp;
            std::string disk,error;
            if (!Read(disk,error)) { Status(error); return; }
            if (disk == original_) return;
            if (SendMessageW(code_,EM_GETMODIFY,0,0))
            {
                Status("Project file changed on disk. Your unsaved edits are still here.");
                return;
            }
            original_=std::move(disk); DisplaySource();
            if (refreshed_) refreshed_();
            Preview("Reloaded  |  ");
        }
        void Status(const std::string& s) { SetWindowTextW(status_, Wide(s).c_str()); }

        void Preview(const std::string& prefix)
        {
            if (!zonePreview_)
            {
                Status(prefix + "Check the source here. Run this script in context with Test Game.");
                return;
            }
            wi::scene::Scene scene;
            auto id = scene.Entity_CreateTransform("Preview zone");
            std::string error;
            if (!bridge::AssignPersistentEntityId(scene, id, attachment_.ownerEntityId, error)) { Status(error); return; }
            auto doc = bridge::CreateScriptDocument(bridge::GenerateStableId(), bridge::GenerateStableId(), "Content/Scenes/Preview.wiscene", "zone-preview");
            doc.attachments.push_back(attachment_);
            doc.attachments.back().order = 0;
            std::string result;
            runtime::RuntimeScriptRuntime lua;
            const std::string edge = bridge::zones::EdgeEvent(zone_.behaviour, enter_);
            lua.SetGameplayEventObserver([&](const bridge::GameplayEvent& e) {
                if (e.name == edge) return;
                std::string action = e.name;
                if (e.name == "zone.complete") action = "Complete level";
                if (e.name == "zone.forward.enter" || e.name == "zone.forward.exit")
                    action = e.payload.empty() ? "No event configured" : "Send " + e.payload;
                if (!result.empty()) result += ", ";
                result += action;
            });
            if (!lua.StartScene(doc, scene, root_, error)) { Status(prefix + error); return; }
            bridge::GameplayEvent e;
            e.name = edge; e.targetEntityId = e.senderEntityId = attachment_.ownerEntityId;
            e.payload = zone_.behaviour==bridge::zones::Behaviour::Trigger ? (enter_ ? zone_.enter : zone_.exit)
                : (enter_ ? zone_.primary : zone_.secondary);
            if (!lua.EnqueueGameplayEvent(std::move(e), error)) { Status(prefix + error); return; }
            lua.Update(0); lua.Update(0);
            for (const auto& diagnostic : lua.Diagnostics())
                if (diagnostic.disabledInstance) { Status(prefix + diagnostic.message); return; }
            Status(prefix + (enter_ ? "Enter" : "Exit") + " preview  |  " + (result.empty() ? "No event emitted" : result));
        }
        bool ValidateDraft(std::string& bytes)
        {
            const auto source = Utf8(Text());
            if (source.empty()) { Status("Enter valid UTF-8 Lua source."); return false; }
            bytes = bom_ ? "\xef\xbb\xbf" : "";
            for (size_t i=0; i<source.size(); ++i)
            {
                if (source[i] == '\r' || source[i] == '\n')
                {
                    bytes += crlf_ ? "\r\n" : "\n";
                    if (source[i]=='\r' && i+1 < source.size() && source[i+1]=='\n') ++i;
                }
                else bytes += source[i];
            }
            if (bytes.size() > bridge::MaximumScriptSourceBytes) { Status("Lua source exceeds the project limit."); return false; }
            // The existing metadata evaluator compiles the full Lua chunk and checks its declaration.
            // Use a separate project root so a rejected draft never replaces the working file.
            std::error_code ec;
            auto temp = std::filesystem::temp_directory_path(ec) / ("RenegadeZoneDraft-" + bridge::GenerateStableId());
            if (ec || !std::filesystem::create_directory(temp,ec)) { Status("Could not stage the draft."); return false; }
            struct Cleanup { std::filesystem::path path; ~Cleanup(){ std::error_code ignored; std::filesystem::remove_all(path,ignored); } } cleanup{temp};
            const auto staged = temp / "Content/Scripts/Draft.lua";
            std::filesystem::create_directories(staged.parent_path(),ec);
            std::ofstream file(staged,std::ios::binary);
            file.write(bytes.data(),bytes.size()); file.close();
            if (ec || !file) { Status("Could not stage the draft."); return false; }
            const auto metadata = bridge::EvaluateScriptMetadata(temp.generic_u8string(), "Content/Scripts/Draft.lua");
            if (!metadata.succeeded)
            {
                const auto problem = metadata.diagnostics.empty() ? std::string("Could not validate this script.") :
                    metadata.diagnostics.front().message;
                // Lua reports chunk errors as filename:line: description.
                const auto name = problem.find("Draft.lua");
                const auto colon = name == std::string::npos ? name : problem.find(':', name);
                if (colon != std::string::npos)
                {
                    const auto end = problem.find_first_not_of("0123456789", colon + 1);
                    if (end != std::string::npos && end > colon+1 && problem[end] == ':')
                    {
                        const auto number = problem.substr(colon + 1, end - colon - 1);
                        SetDlgItemTextW(window_, Line, Wide(number).c_str());
                        Jump();
                        Status("Line " + number + problem.substr(end));
                        return false;
                    }
                }
                Status(problem);
                return false;
            }
            if (metadata.descriptor.presentation != attachment_.presentation)
            {
                Status("Keep the role used by the current attachment (ACTION, SCRIPT or GLOBAL SCRIPT).");
                return false;
            }
            return true;
        }
        void CheckSource()
        {
            std::string bytes;
            if (ValidateDraft(bytes)) Status("Lua syntax and attachment role checked. No changes written.");
        }
        bool SaveSource()
        {
            if (!Modified()) { Preview(""); return true; }
            std::string bytes, current, error;
            if (!ValidateDraft(bytes)) return false;
            if (!Read(current,error)) { Status(error); return false; }
            if (current != original_) { Status("The file changed on disk. Copy your edits before reopening it."); return false; }
            bridge::ProjectDocumentWrite write;
            write.destinationPath = Path().generic_u8string();
            write.content.assign(bytes.begin(),bytes.end());
            bridge::ProjectDocumentTransactionOptions options;
            options.allowedRoot = root_;
            options.journalDirectory = (std::filesystem::u8path(root_) / "Intermediate/Transactions").generic_u8string();
            auto saved = bridge::ProjectDocumentTransaction{}.Execute({std::move(write)},options);
            if (!saved.success) { Status(saved.message); return false; }
            original_ = std::move(bytes);
            SendMessageW(code_, EM_SETMODIFY, FALSE, 0);
            if (refreshed_) refreshed_();
            InvalidateRect(window_, nullptr, FALSE);
            Preview("Saved  |  ");
            return true;
        }
        static LRESULT CALLBACK TextProc(HWND h,UINT m,WPARAM w,LPARAM l)
        {
            auto* self = reinterpret_cast<ZoneScriptEditor*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            const bool source = h == self->code_;
            const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (m == WM_KEYDOWN)
            {
                if (w == VK_F3) { self->Locate((GetKeyState(VK_SHIFT)&0x8000) != 0); return 0; }
                if (ctrl && w == 'S') { self->SaveSource(); return 0; }
                if (ctrl && w == VK_RETURN) { self->CheckSource(); return 0; }
                if (ctrl && (w == 'F' || w == 'G'))
                {
                    HWND field = self->Item(w == 'F' ? Find : Line);
                    SetFocus(field);
                    SendMessageW(field, EM_SETSEL, 0, -1);
                    return 0;
                }
                if (!source && w == VK_ESCAPE) { SetFocus(self->code_); return 0; }
                if (!source && w == VK_RETURN)
                {
                    if (h == self->Item(Line)) self->Jump();
                    else self->Locate(false);
                    return 0;
                }
            }
            if (m == WM_CHAR && (w == 19 || w == 6 || w == 7 || w == 10 ||
                (w == VK_RETURN && (ctrl || !source)))) return 0;
            if (source && (m == WM_PASTE || (m == WM_CHAR && w == 22)))
                return SendMessageW(h, EM_PASTESPECIAL, CF_UNICODETEXT, 0);
            return CallWindowProcW(source ? self->nativeEdit_ : self->fieldProc_,h,m,w,l);
        }

        static LRESULT CALLBACK Proc(HWND h,UINT m,WPARAM w,LPARAM l)
        {
            if (m == WM_NCCREATE)
            {
                auto* instance = static_cast<ZoneScriptEditor*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
                SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(instance));
            }
            auto* self = reinterpret_cast<ZoneScriptEditor*>(GetWindowLongPtrW(h,GWLP_USERDATA));
            if (!self) return DefWindowProcW(h,m,w,l);
            switch(m)
            {
                case WM_TIMER:
                    if (w == 1) self->CheckExternalSave();
                    if (w == 2) { KillTimer(h, 2); self->ColourSource(); }
                    return 0;
                case WM_ERASEBKGND: return 1;
                case WM_PAINT: {
                    PAINTSTRUCT ps{};
                    HDC dc = BeginPaint(h, &ps);
                    if (self->code_) self->Draw(dc);
                    EndPaint(h, &ps);
                    return 0;
                }
                case WM_DRAWITEM:
                    self->Button(*reinterpret_cast<DRAWITEMSTRUCT*>(l));
                    return TRUE;
                case WM_CTLCOLORSTATIC:
                case WM_CTLCOLOREDIT: {
                    HDC dc=reinterpret_cast<HDC>(w);
                    SetTextColor(dc,ink);
                    SetBkColor(dc,m==WM_CTLCOLOREDIT ? canvas : panel);
                    return reinterpret_cast<LRESULT>(m==WM_CTLCOLOREDIT ? self->sourceBackground_ : self->background_);
                }
                case WM_GETMINMAXINFO:
                    reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {880, 430};
                    return 0;
                case WM_SIZE:
                    if (self->code_ && w != SIZE_MINIMIZED) self->Layout(LOWORD(l), HIWORD(l));
                    break;
                case WM_NOTIFY:
                    if (!self->colouring_ && reinterpret_cast<NMHDR*>(l)->code == EN_SELCHANGE)
                        InvalidateRect(h, nullptr, FALSE);
                    break;
                case WM_COMMAND:
                    if (LOWORD(w) == Source && !self->colouring_)
                    {
                        if (HIWORD(w) == EN_CHANGE)
                        {
                            SetTimer(h, 2, 240, nullptr);
                            self->Status(self->zonePreview_ ?
                                "Check the draft before saving. Zone previews use the saved file." :
                                "Check the draft before saving. Changes affect every attachment using this file.");
                        }
                        if (HIWORD(w) == EN_MAXTEXT) self->Status("Source length limit reached.");
                        InvalidateRect(h, nullptr, FALSE);
                    }
                    if (HIWORD(w) != BN_CLICKED) break;
                    if (LOWORD(w) == Save || LOWORD(w) == Check || LOWORD(w) == Enter || LOWORD(w) == Exit)
                        SetFocus(self->code_);
                    if (LOWORD(w)==Save) self->SaveSource();
                    if (LOWORD(w)==Check) self->CheckSource();
                    if (LOWORD(w)==Go) self->Jump();
                    if (LOWORD(w)==Next || LOWORD(w)==Previous) self->Locate(LOWORD(w)==Previous);
                    if (LOWORD(w)==Enter || LOWORD(w)==Exit) {
                        self->enter_ = LOWORD(w)==Enter;
                        self->Preview(self->Modified() ? "Saved source  |  " : "");
                    }
                    break;

                case WM_CLOSE:
                    if (SendMessageW(self->code_,EM_GETMODIFY,0,0)) {
                        int choice=MessageBoxW(h,L"Save changes to this project script?",L"Script Editor",MB_YESNOCANCEL);
                        if (choice==IDCANCEL || (choice==IDYES && !self->SaveSource())) return 0;
                    }
                    DestroyWindow(h); return 0;
                case WM_NCDESTROY:
                    self->window_=nullptr; self->code_=nullptr; self->status_=nullptr; self->refreshed_={}; break;
            }
            return DefWindowProcW(h,m,w,l);
        }
    public:
        ~ZoneScriptEditor()
        {
            if (window_) DestroyWindow(window_);
            DeleteObject(ui_); DeleteObject(heading_);
            DeleteObject(font_); DeleteObject(sourceBackground_); DeleteObject(background_);
        }
        bool Open(HWND owner,const std::string& root,const bridge::ScriptAttachment& attachment,
                  const bridge::zones::Definition& zone,std::function<void()> refreshed,std::string& error, bool zonePreview = true)
        {
            if(window_) {
                if (zonePreview == zonePreview_ && root==root_ && relative_==attachment.sourcePath && attachment.scriptInstanceId==attachment_.scriptInstanceId) {
                    zone_ = zone;
                    refreshed_ = std::move(refreshed);
                    if (IsIconic(window_)) ShowWindow(window_, SW_RESTORE);
                    SetForegroundWindow(window_);
                    return true;
                }
                SendMessageW(window_,WM_CLOSE,0,0);
                if (window_) { SetForegroundWindow(window_); return true; }
            }
            static const auto rich = LoadLibraryExW(L"Msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!rich) { error = "Windows Rich Edit is unavailable."; return false; }
            zonePreview_ = zonePreview;
            root_=root; relative_=attachment.sourcePath; attachment_=attachment; zone_=zone; enter_=true;
            if (!Read(original_,error)) return false;
            WNDCLASSW type{}; type.lpfnWndProc=Proc; type.hInstance=GetModuleHandleW(nullptr);
            type.lpszClassName=L"RenegadeZoneLuaEditor"; type.hCursor=LoadCursorW(nullptr,IDC_ARROW);
            type.hbrBackground=GetSysColorBrush(COLOR_BTNFACE);
            if (!RegisterClassW(&type) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) { error="Cannot register Lua editor.";return false; }
            const auto title=L"Renegade Studio  /  "+Path().filename().wstring();
            window_=CreateWindowExW(0,type.lpszClassName,title.c_str(),WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1080,700,owner,nullptr,type.hInstance,this);
            if(!window_){error="Cannot open Lua editor.";return false;}
            refreshed_=std::move(refreshed);
            auto child=[&](const wchar_t* cls,const wchar_t* label,DWORD style,int id){
                return CreateWindowExW(0,cls,label,WS_CHILD|WS_VISIBLE|style,0,0,0,0,window_,reinterpret_cast<HMENU>(INT_PTR(id)),type.hInstance,nullptr);
            };
            constexpr DWORD button = WS_TABSTOP|BS_OWNERDRAW;
            child(L"BUTTON", L"Save   Ctrl+S", button, Save);
            child(L"BUTTON", L"Check draft", button, Check);
            child(L"BUTTON", L"Prev", button, Previous);
            child(L"BUTTON", L"Next", button, Next);
            child(L"BUTTON", L"Go", button, Go);
            if (zonePreview_)
            {
                child(L"BUTTON", L"Preview enter", button, Enter);
                child(L"BUTTON", L"Preview exit", button, Exit);
            }
            for (int id : {Find, Line})
            {
                auto h = child(L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL|(id == Line ? ES_NUMBER : 0),id);
                SendMessageW(h, WM_SETFONT, WPARAM(ui_), FALSE);
                SendMessageW(h, EM_SETLIMITTEXT, id == Line ? 8 : 256, 0);
                SetWindowLongPtrW(h,GWLP_USERDATA,LONG_PTR(this));
                fieldProc_=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(h,GWLP_WNDPROC,LONG_PTR(&TextProc)));
            }
            status_=child(L"STATIC",L"",SS_LEFT|SS_NOPREFIX,Message);
            SendMessageW(status_, WM_SETFONT, WPARAM(ui_), FALSE);
            code_=child(L"RICHEDIT50W",L"",WS_TABSTOP|ES_MULTILINE|ES_AUTOVSCROLL|ES_AUTOHSCROLL|
                ES_WANTRETURN|ES_NOOLEDRAGDROP|ES_NOHIDESEL|WS_HSCROLL|WS_VSCROLL,Source);
            if (!code_ || !status_ || !Item(Line) || !Item(Find))
            {
                DestroyWindow(window_);
                error="Could not create Lua editor controls.";
                return false;
            }
            SetWindowLongPtrW(code_,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
            nativeEdit_=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(code_,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(&TextProc)));
            SendMessageW(code_,WM_SETFONT,reinterpret_cast<WPARAM>(font_),FALSE);
            SendMessageW(code_, EM_SETBKGNDCOLOR, 0, canvas);
            CHARFORMAT2W format{};
            format.cbSize = sizeof(format);
            format.dwMask = CFM_COLOR;
            format.crTextColor = ink;
            SendMessageW(code_, EM_SETCHARFORMAT, SCF_DEFAULT, LPARAM(&format));
            SendMessageW(code_, EM_EXLIMITTEXT, 0, bridge::MaximumScriptSourceBytes);
            SendMessageW(code_, EM_SETEVENTMASK, 0, ENM_CHANGE|ENM_SELCHANGE|ENM_SCROLL);

            DisplaySource(); RECT rc;GetClientRect(window_,&rc);SendMessageW(window_,WM_SIZE,0,MAKELPARAM(rc.right,rc.bottom));
            std::error_code ec; observed_ = std::filesystem::last_write_time(Path(),ec);
            SetTimer(window_,1,750,nullptr);
            ShowWindow(window_,SW_SHOW); SetFocus(code_); Preview(""); return true;
        }
    };
}
