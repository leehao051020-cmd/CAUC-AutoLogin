// 中国民航大学宿舍网登录助手 | Windows 10/11, C++17, UTF-8
// MSVC 编译命令见说明。只在用户设置后启用登录，不需要管理员权限。
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <wincred.h>
#include <objbase.h>
#include <oleauto.h>
#include <initguid.h>
#include <netlistmgr.h>
#include <string>
#include <string_view>
#include <cwchar>
#include <utility>

using std::wstring;
using std::string;
using std::string_view;
using std::wstring_view;
constexpr wchar_t host[] = L"192.168.100.200";
constexpr wchar_t target[] = L"CAUCLogin/192.168.100.200";
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t runName[] = L"CAUCLogin.Dorm";
constexpr wchar_t title[] = L"中国民航大学 · 校园网登录";
constexpr wchar_t prefs[] = L"Software\\CAUCLogin";

template<class T> void wipe(T& s) {
    if (!s.empty()) SecureZeroMemory(s.data(), s.size()*sizeof(typename T::value_type));
    s.clear();
}

// Windows 可能给同名的网络配置文件附加数字，如 CAUC-DORM 3。
bool isDorm(wstring_view name) {
    constexpr wstring_view base = L"CAUC-DORM";
    if (name == base) return true;
    if (name.size() <= base.size()+1 || name.substr(0,base.size()) != base ||
        name[base.size()] != L' ') return false;
    return name.find_first_not_of(L"0123456789",base.size()+1) == wstring_view::npos;
}
bool onCampus() {
    INetworkListManager* manager = nullptr;
    if (FAILED(CoCreateInstance(CLSID_NetworkListManager,nullptr,CLSCTX_ALL,
                                IID_INetworkListManager,(void**)&manager))) return false;
    IEnumNetworks* list = nullptr;
    bool found = false;
    if (SUCCEEDED(manager->GetNetworks(NLM_ENUM_NETWORK_CONNECTED,&list))) {
        INetwork* network = nullptr;
        ULONG count = 0;
        while (!found && list->Next(1,&network,&count) == S_OK) {
            BSTR name = nullptr;
            if (SUCCEEDED(network->GetName(&name)) && name) found = isDorm(name);
            SysFreeString(name);
            network->Release();
        }
        list->Release();
    }
    manager->Release();
    return found;
}

struct Internet {
    HINTERNET h;
    ~Internet() { if (h) WinHttpCloseHandle(h); }
};

// 无代理，不跟随跳转，不使用 Windows 集成身份验证。只允许固定目的地址。
string get(const wchar_t* path, INTERNET_PORT port=80) {
    Internet session{WinHttpOpen(L"CAUCLogin/1.0 (Windows)",WINHTTP_ACCESS_TYPE_NO_PROXY,
                                  nullptr,nullptr,0)};
    if (!session.h || !WinHttpSetTimeouts(session.h,2500,3000,3000,4500)) return {};
    Internet conn{WinHttpConnect(session.h,host,port,0)};
    if (!conn.h) return {};
    Internet req{WinHttpOpenRequest(conn.h,L"GET",path,nullptr,L"http://192.168.100.200/",
                                    nullptr,WINHTTP_FLAG_REFRESH | WINHTTP_FLAG_ESCAPE_DISABLE)};
    DWORD flags = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION |
                  WINHTTP_DISABLE_COOKIES;
    DWORD size = sizeof(DWORD), status = 0;
    if (!req.h || !WinHttpSetOption(req.h,WINHTTP_OPTION_DISABLE_FEATURE,&flags,sizeof(flags)) ||
        !WinHttpSendRequest(req.h,L"Cache-Control: no-store\r\n",-1,nullptr,0,0,0) ||
        !WinHttpReceiveResponse(req.h,nullptr) ||
        !WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             nullptr,&status,&size,nullptr) || status != 200) return {};
    char buf[4096];
    string result;
    for (;;) {
        DWORD n = 0;
        if (!WinHttpReadData(req.h,buf,sizeof(buf),&n) || result.size()+n>65536) return {};
        if (!n) return result;
        result.append(buf,n);
    }
}

// 保留 Dr.COM 的 JSONP 包装，但从不执行服务器返回的脚本。
string_view trim(string_view s) {
    auto i = s.find_first_not_of(" \r\n\t");
    return i == s.npos ? string_view{} : s.substr(i,s.find_last_not_of(" \r\n\t")-i+1);
}
string_view jsonp(string_view s) {
    s=trim(s);
    if (!s.empty() && s.back()==';') s=trim(s.substr(0,s.size()-1));
    if (s.size()<10 || s.substr(0,7)!="dr1001(" || s.back()!=')') return {};
    auto j=trim(s.substr(7,s.size()-8));
    if (j.size()<2 || j.front()!='{' || j.back()!='}') return {};
    return trim(j.substr(1,j.size()-2));
}
enum class State { unknown, offline, online };
State parseStatus(string_view data) {
    auto j=jsonp(data);
    if (j.substr(0,8)!="\"result\"") return State::unknown;
    j=trim(j.substr(8));
    if (j.empty() || j.front()!=':') return State::unknown;
    j=trim(j.substr(1));
    auto v=trim(j.substr(0,j.find(',')));
    if (v=="1" || v=="\"1\"") return State::online;
    if (v=="0" || v=="\"0\"") return State::offline;
    return State::unknown;
}
bool expectedConfig(string_view data) {
    auto j=jsonp(data);
    for (const char* key : {"\"code\":1,", "\"program_index\":\"1dh0qH1634186005\"",
         "\"page_name\":\"CAUC\"", "\"login_method\":\"0\"", "\"en_md5\":\"0\""}) {
        if (j.find(key)==j.npos) return false;
    }
    return true;
}
wstring nonce() { return L"&v="+std::to_wstring(GetTickCount64()%1000000)+L"&lang=zh"; }
State check() {
    auto response=get((L"/drcom/chkstatus?callback=dr1001&jsVersion=4.1.3"+nonce()).c_str());
    auto state=parseStatus(response);
    wipe(response);
    return state;
}
bool configOK() {
    return expectedConfig(get((L"/eportal/portal/page/loadConfig?callback=dr1001"
                               L"&program_index=1dh0qH1634186005&jsVersion=4.1.3"+nonce()).c_str(),801));
}

bool encode(wstring& out, wstring_view value) {
    if (value.empty() || value.size()>512) return false;
    char bytes[2048];
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),(int)value.size(),
                              bytes,sizeof(bytes),nullptr,nullptr);
    constexpr wchar_t hex[]=L"0123456789ABCDEF";
    for (int i=0;i<n;++i) {
        unsigned char c=bytes[i];
        if ((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') ||
            c=='-' || c=='_' || c=='.' || c=='~') out+=wchar_t(c);
        else { out+=L'%'; out+=hex[c>>4]; out+=hex[c&15]; }
    }
    SecureZeroMemory(bytes,sizeof(bytes));
    return n!=0;
}

// 参数与 CAUC 电脑端 pc.js、a40.js 的 default_login 对齐。不要记录请求 URL。
bool makePath(wstring& path, wstring_view user, wstring_view pass) {
    path.reserve(16000);
    path=L"/drcom/login?callback=dr1001&DDDDD=";
    if (!encode(path,user)) return false;
    path+=L"&upass=";
    if (!encode(path,pass)) return false;
    path+=L"&0MKKey=123456&R1=0&R2=&R3=0&R6=0&para=00&v6ip="
          L"&terminal_type=1&lang=zh&jsVersion=4.1.3";
    path+=nonce();
    return true;
}
struct Credential {
    PCREDENTIALW p=nullptr;
    Credential() { CredReadW(target,CRED_TYPE_GENERIC,0,&p); }
    ~Credential() {
        if (p) {
            if (p->CredentialBlob) SecureZeroMemory(p->CredentialBlob,p->CredentialBlobSize);
            CredFree(p);
        }
    }
    Credential(const Credential&)=delete;
    Credential& operator=(const Credential&)=delete;
};
bool storeLogin(wstring& user, wstring& password) {
    CREDENTIALW c{};
    c.Type=CRED_TYPE_GENERIC;
    c.TargetName=const_cast<wchar_t*>(target);
    c.UserName=user.data();
    c.CredentialBlob=(BYTE*)password.data();
    c.CredentialBlobSize=(DWORD)(password.size()*sizeof(wchar_t));
    c.Persist=CRED_PERSIST_LOCAL_MACHINE;
    return CredWriteW(&c,0)!=0;
}
enum Result { Already, LoggedIn, OtherNetwork, NoStatus, Changed, NeedSetup, Unconfirmed, Busy };
const wchar_t* describe(Result r) {
    switch(r) {
    case Already: return L"校园网已在线，未提交账号和密码。";
    case LoggedIn: return L"登录成功，已确认校园网在线。";
    case OtherNetwork: return L"未连接 CAUC-DORM，已跳过登录。";
    case NoStatus: return L"未能确认校园网状态，请检查网络或代理设置。";
    case Changed: return L"未能核对学校认证配置，已停止。请打开学校网页查看。";
    case NeedSetup: return L"请先填写账号和密码并保存。";
    case Unconfirmed: return L"提交一次后仍未确认在线，请在学校网页检查账号或验证提示。";
    default: return L"登录检查正在进行，请稍后再试。";
    }
}
struct JobLock {
    HANDLE h=CreateMutexW(nullptr,FALSE,L"Local\\CAUCLogin.Dorm.Job");
    bool acquired=false;
    JobLock() {
        DWORD r=h ? WaitForSingleObject(h,0) : WAIT_FAILED;
        acquired=r==WAIT_OBJECT_0 || r==WAIT_ABANDONED;
    }
    ~JobLock() { if (acquired) ReleaseMutex(h); if (h) CloseHandle(h); }
};
// 仅等待网络就绪。每次运行最多调用一次登录接口，随后只读查询在线状态。
Result login(bool startup) {
    JobLock lock;
    if (!lock.acquired) return Busy;
    ULONGLONG until=GetTickCount64()+(startup?120000:0);
    Result failure=OtherNetwork;
    do {
        if (!onCampus()) failure=OtherNetwork;
        else {
            State s=check();
            if (s==State::online) return Already;
            if (s==State::offline) {
                if (!configOK()) return Changed;
                if (!onCampus()) return OtherNetwork;
                wstring path;
                bool valid=false;
                {
                    Credential c;
                    if (c.p && c.p->UserName && c.p->CredentialBlob &&
                        c.p->CredentialBlobSize%sizeof(wchar_t)==0) {
                        valid=makePath(path,c.p->UserName,
                             wstring_view((wchar_t*)c.p->CredentialBlob,c.p->CredentialBlobSize/sizeof(wchar_t)));
                    }
                }
                if (!valid) { wipe(path); return NeedSetup; }
                auto reply=get(path.c_str());
                wipe(path);
                wipe(reply);
                for (DWORD delay : {1000u,2000u,3000u}) {
                    Sleep(delay);
                    if (!onCampus()) break;
                    if (check()==State::online) return LoggedIn;
                }
                return Unconfirmed;
            }
            failure=NoStatus;
        }
        if (GetTickCount64()>=until) break;
        Sleep(4000);
    } while (GetTickCount64()<until);
    return failure;
}

wstring regRead(const wchar_t* key, const wchar_t* name) {
    wchar_t buf[1024]{};
    DWORD bytes=sizeof(buf);
    if (RegGetValueW(HKEY_CURRENT_USER,key,name,RRF_RT_REG_SZ,nullptr,buf,&bytes)!=ERROR_SUCCESS)
        return {};
    return buf;
}
bool regWrite(const wchar_t* key,const wchar_t* name,const wstring& s) {
    return RegSetKeyValueW(HKEY_CURRENT_USER,key,name,REG_SZ,s.c_str(),
                          DWORD((s.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
}
wstring command() {
    wchar_t path[MAX_PATH]{};
    DWORD n=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if (!n || n>=MAX_PATH || n+9>=260) return {};
    return L"\""+wstring(path)+L"\" --auto";
}
bool enabled() {
    auto cmd=command();
    return !cmd.empty() && regRead(runKey,runName)==cmd;
}
bool disableRun() {
    LSTATUS e=RegDeleteKeyValueW(HKEY_CURRENT_USER,runKey,runName);
    return e==ERROR_SUCCESS || e==ERROR_FILE_NOT_FOUND;
}
wstring record(Result r) {
    SYSTEMTIME t{};
    GetLocalTime(&t);
    wchar_t stamp[60];
    swprintf(stamp,60,L"%02d-%02d  %02d:%02d    ",t.wMonth,t.wDay,t.wHour,t.wMinute);
    wstring line=wstring(stamp)+describe(r);
    regWrite(prefs,L"LastResult",line);
    return line;
}

// 无参数启动时显示设置。手动登录在工作线程中执行，窗口始终能响应。
namespace ui {
enum Id { User=101, Pass, Save, Check, Disable, Forget, Status, Flag };
int dpi=96;
HFONT body=nullptr,heading=nullptr;
bool running=false;
constexpr UINT finished=WM_APP+1;
int px(int x) { return MulDiv(x,dpi,96); }
HWND add(HWND w,const wchar_t* cls,const wchar_t* text,int id,int x,int y,
         int width,int height,DWORD style=0,HFONT font=nullptr,DWORD extra=0) {
    HWND child=CreateWindowExW(extra,cls,text,WS_CHILD|WS_VISIBLE|style,
        px(x),px(y),px(width),px(height),w,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
    SendMessageW(child,WM_SETFONT,(WPARAM)(font?font:body),TRUE);
    return child;
}
void show(HWND w,const wstring& s) { SetDlgItemTextW(w,Status,s.c_str()); }
void refresh(HWND w) {
    bool active=enabled();
    SetDlgItemTextW(w,Flag,active?L"已启用自动登录":L"本程序未启用");
    EnableWindow(GetDlgItem(w,Disable),!running && !regRead(runKey,runName).empty());
    for (int id : {User,Pass,Save,Check,Forget}) EnableWindow(GetDlgItem(w,id),!running);
}
void layout(HWND w) {
    add(w,L"STATIC",L"宿舍网自动登录",0,24,18,282,36,0,heading);
    add(w,L"STATIC",L"",Flag,302,25,158,24,SS_RIGHT);
    add(w,L"STATIC",L"CAUC-DORM     /     192.168.100.200",0,25,58,432,24);
    add(w,L"STATIC",L"校园网账号",0,24,104,100,24);
    add(w,L"STATIC",L"校园网密码",0,24,151,100,24);
    HWND user=add(w,L"EDIT",L"",User,126,100,334,32,WS_TABSTOP|ES_AUTOHSCROLL,0,WS_EX_CLIENTEDGE);
    HWND pass=add(w,L"EDIT",L"",Pass,126,147,334,32,WS_TABSTOP|ES_PASSWORD|ES_AUTOHSCROLL,0,WS_EX_CLIENTEDGE);
    SendMessageW(user,EM_SETLIMITTEXT,200,0);
    SendMessageW(pass,EM_SETLIMITTEXT,256,0);
    {
        Credential c;
        if (c.p && c.p->UserName) SetWindowTextW(user,c.p->UserName);
    }
    add(w,L"STATIC",L"账号按学校网页原样填写。密码存入 Windows 凭据管理器。\r\n学校使用 HTTP 明文传输，请仅在可信校园网使用。",0,24,194,443,55);
    add(w,L"BUTTON",L"保存并启用开机登录",Save,24,254,222,40,WS_TABSTOP|BS_DEFPUSHBUTTON);
    add(w,L"BUTTON",L"用已保存账号登录",Check,258,254,202,40,WS_TABSTOP);
    add(w,L"BUTTON",L"停用开机登录",Disable,24,306,222,36,WS_TABSTOP);
    add(w,L"BUTTON",L"停用并删除凭据",Forget,258,306,202,36,WS_TABSTOP);
    add(w,L"STATIC",L"",0,24,362,436,2,SS_ETCHEDHORZ);
    add(w,L"STATIC",L"",Status,24,379,438,64,SS_NOPREFIX);
    refresh(w);
    auto last=regRead(prefs,L"LastResult");
    show(w,last.empty()?L"首次使用请填写账号和密码。保存后，下次登录 Windows 时将自动检查校园网。":last);
}
void save(HWND w) {
    wchar_t ub[201]{},pb[257]{};
    GetDlgItemTextW(w,User,ub,201);
    GetDlgItemTextW(w,Pass,pb,257);
    wstring user=ub,password=pb;
    SecureZeroMemory(pb,sizeof(pb));
    auto cmd=command();
    bool ok=false;
    if (cmd.empty()) show(w,L"程序路径过长，请移到较短的固定路径后重试。");
    else if (user.empty() || password.empty() || user.front()==L' ' || user.back()==L' ')
        show(w,L"请填写账号和密码，账号首尾不能有空格。");
    else if (!storeLogin(user,password)) show(w,L"无法保存凭据，请检查 Windows 凭据管理器。");
    else if (!regWrite(runKey,runName,cmd) || !enabled())
        show(w,L"凭据已保存，但写入启动项失败。请检查系统启动项设置。");
    else ok=true;
    wipe(password);
    SetDlgItemTextW(w,Pass,L"");
    if (ok) show(w,L"已保存。下次登录 Windows 时自动运行。现在可以关闭窗口，或点右侧登录按钮检查网络。");
    refresh(w);
}
DWORD WINAPI worker(void* arg) {
    HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    Result r=SUCCEEDED(hr)?login(false):OtherNetwork;
    if (SUCCEEDED(hr)) CoUninitialize();
    PostMessageW((HWND)arg,finished,r,0);
    return 0;
}
LRESULT CALLBACK proc(HWND w,UINT message,WPARAM wp,LPARAM lp) {
    switch (message) {
    case WM_CREATE: layout(w); return 0;
    case WM_COMMAND:
        if (HIWORD(wp)!=BN_CLICKED || running) break;
        switch (LOWORD(wp)) {
        case IDOK: case Save: save(w); return 0;
        case IDCANCEL: DestroyWindow(w); return 0;
        case Check: {
            running=true; refresh(w); show(w,L"正在检查校园网，请稍候…");
            HANDLE h=CreateThread(nullptr,0,worker,w,0,nullptr);
            if (h) CloseHandle(h);
            else { running=false; refresh(w); show(w,L"检查未能启动，请稍后重试。"); }
            return 0;
        }
        case Disable:
            show(w,disableRun()?L"已停用开机登录，保留已保存的账号和密码。":L"未能删除启动项。");
            refresh(w); return 0;
        case Forget:
            if (MessageBoxW(w,L"停用开机登录并删除本程序保存的校园网凭据？",title,
                            MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES) {
                bool off=disableRun();
                bool gone=CredDeleteW(target,CRED_TYPE_GENERIC,0) || GetLastError()==ERROR_NOT_FOUND;
                if (gone) {
                    SetDlgItemTextW(w,User,L""); SetDlgItemTextW(w,Pass,L"");
                    RegDeleteKeyValueW(HKEY_CURRENT_USER,prefs,L"LastResult");
                }
                show(w,off && gone?L"已停用并删除保存的凭据。":L"清理未完成，请检查启动项和凭据管理器。");
                refresh(w);
            }
            return 0;
        }
        break;
    case finished:
        running=false; refresh(w); show(w,record((Result)wp)); return 0;
    case WM_CLOSE:
        if (running) { show(w,L"请等待本次登录检查结束后再关闭。"); return 0; }
        break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w,message,wp,lp);
}
int open(HINSTANCE instance) {
    SetProcessDPIAware();
    HDC dc=GetDC(nullptr);
    dpi=GetDeviceCaps(dc,LOGPIXELSY);
    ReleaseDC(nullptr,dc);
    body=CreateFontW(-px(15),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    heading=CreateFontW(-px(23),0,0,0,FW_BOLD,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
    WNDCLASSW wc{};
    wc.hInstance=instance; wc.lpszClassName=L"CAUC_Dorm_Settings";
    wc.lpfnWndProc=proc; wc.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW); wc.hIcon=LoadIconW(nullptr,IDI_APPLICATION);
    if (!RegisterClassW(&wc)) return 10;
    RECT r{0,0,px(484),px(451)};
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    AdjustWindowRect(&r,style,FALSE);
    int width=r.right-r.left,height=r.bottom-r.top;
    HWND w=CreateWindowW(wc.lpszClassName,title,style,(GetSystemMetrics(SM_CXSCREEN)-width)/2,
        (GetSystemMetrics(SM_CYSCREEN)-height)/2,width,height,nullptr,nullptr,instance,nullptr);
    if (!w) return 11;
    ShowWindow(w,SW_SHOWNORMAL);
    SetFocus(GetDlgItem(w,User));
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        if (!IsDialogMessageW(w,&msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    DeleteObject(body); DeleteObject(heading);
    return 0;
}
}

// 本地逻辑自检不读凭据、不联网。--check 只读检查网络、配置及在线状态。
int selfTest() {
    if (!isDorm(L"CAUC-DORM 3") || !isDorm(L"CAUC-DORM") ||
        isDorm(L"CAUC-DORM-extra") || isDorm(L"CAUC-DORM ") || isDorm(L"Other")) return 31;
    if (parseStatus("  dr1001({\"result\":1,\"abc\":0})\r\n")!=State::online ||
        parseStatus("dr1001({\"result\":\"0\"});")!=State::offline ||
        parseStatus("<html>error</html>")!=State::unknown ||
        parseStatus("dr1001({\"result\":10})")!=State::unknown ||
        parseStatus("other({\"result\":0})")!=State::unknown) return 32;
    wstring path;
    if (!makePath(path,L"test@dx",L"中 +&%#?") ||
        path.find(L"DDDDD=test%40dx&upass=%E4%B8%AD%20%2B%26%25%23%3F&0MKKey=")==path.npos ||
        path.find(L"R1=0&R2=&R3=0&R6=0&para=00")==path.npos) return 33;
    if (expectedConfig("dr1001({\"code\":1,\"page_name\":\"CAUC\"})")) return 34;
    return 0;
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR args,int) {
    string_view mode=args;
    if (mode=="--self-test") return selfTest();
    HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) return 12;
    int code=0;
    if (mode=="--check") {
        if (!onCampus()) code=21;
        else if (!configOK()) code=22;
        else {
            auto s=check();
            code=s==State::online?0:(s==State::offline?20:23);
        }
    } else if (mode=="--auto") {
        if (enabled()) { Result r=login(true); record(r); code=(int)r; }
    } else if (mode.empty()) code=ui::open(instance);
    else code=13;
    CoUninitialize();
    return code;
}
