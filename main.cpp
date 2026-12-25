#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <tlhelp32.h>
#include <dxgi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <dwmapi.h>
#include <string>
#include <vector>
#pragma comment(lib,"user32.lib")
#pragma comment(lib,"gdi32.lib")
#pragma comment(lib,"gdiplus.lib")
#pragma comment(lib,"advapi32.lib")
#pragma comment(lib,"dxgi.lib")
#pragma comment(lib,"pdh.lib")
#pragma comment(lib,"dwmapi.lib")
using namespace Gdiplus;

typedef LONG (NTAPI *SysInfo)(int,PVOID,ULONG,PULONG);
typedef LONG (NTAPI *SetSys)(int,PVOID,ULONG);
typedef LONG (NTAPI *QTimer)(PULONG,PULONG,PULONG);
typedef LONG (NTAPI *STimer)(ULONG,BOOLEAN,PULONG);
SysInfo ntQuery; SetSys ntSet; QTimer qTimer; STimer sTimer;

struct Saved { DWORD pid,set; DWORD_PTR aff; };
std::vector<Saved> saved;
std::vector<std::wstring> stopped;
const wchar_t* NAMES[7]={L"Limpar RAM automática (livre < 15%)",L"Modo foco (prioridades)",L"Jogo nos núcleos físicos, sem o 0",
  L"Pausar serviços e Windows Update",L"Timer de 0,5 ms",L"Limpar DNS ao abrir o jogo",L"Fechar Xbox Game Bar"};
DWORD flags=0x7B; bool on=true,active=false,timerSet=false;
wchar_t games[512]=L"cs2.exe;javaw.exe";
float S=1; HWND hEdit;
double ramT=1,ramU=0,standby=0,vramT=0,vramU=0; ULONGLONG lastPurge=0;
PDH_HQUERY query; PDH_HCOUNTER counter;
const double GB=1073741824.0;

void Privilege(){
  HANDLE t; TOKEN_PRIVILEGES p={1};
  if(!OpenProcessToken(GetCurrentProcess(),TOKEN_ADJUST_PRIVILEGES,&t))return;
  LookupPrivilegeValueW(0,L"SeProfileSingleProcessPrivilege",&p.Privileges[0].Luid);
  p.Privileges[0].Attributes=SE_PRIVILEGE_ENABLED;
  AdjustTokenPrivileges(t,FALSE,&p,0,0,0); CloseHandle(t);
}
void Purge(){ int cmd=4; if(ntSet) ntSet(80,&cmd,sizeof cmd); lastPurge=GetTickCount64(); }

void Monitor(){
  MEMORYSTATUSEX m={sizeof m}; GlobalMemoryStatusEx(&m);
  ramT=m.ullTotalPhys/GB; ramU=(m.ullTotalPhys-m.ullAvailPhys)/GB;
  ULONG_PTR l[22]={0};
  if(ntQuery && ntQuery(80,l,sizeof l,0)>=0){
    SYSTEM_INFO si; GetSystemInfo(&si);
    double pg=si.dwPageSize, sb=0; for(int i=5;i<13;i++) sb+=(double)l[i];
    standby=sb*pg/GB;
    double freeRam=(double)(l[0]+l[1])*pg/GB;
    if(on&&(flags&1)&&freeRam<ramT*0.15&&standby>0.5&&GetTickCount64()-lastPurge>30000) Purge();
  }
  DWORD size=0,n=0;
  PdhCollectQueryData(query);
  if(PdhGetFormattedCounterArrayW(counter,PDH_FMT_LARGE,&size,&n,0)==PDH_MORE_DATA){
    std::vector<BYTE> b(size); auto it=(PDH_FMT_COUNTERVALUE_ITEM_W*)b.data();
    if(PdhGetFormattedCounterArrayW(counter,PDH_FMT_LARGE,&size,&n,it)==ERROR_SUCCESS){
      vramU=0; for(DWORD i=0;i<n;i++){ double v=it[i].FmtValue.largeValue/GB; if(v>vramU)vramU=v; }
    }
  }
}

// Só altera o que está no padrão (prioridade Normal). Ajuste do usuário é mantido.
void Touch(DWORD pid,DWORD prio,bool game){
  for(auto&s:saved) if(s.pid==pid) return;
  HANDLE h=OpenProcess(PROCESS_SET_INFORMATION|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
  if(!h)return;
  Saved s={pid,0,0};
  if((flags&2)&&GetPriorityClass(h)==NORMAL_PRIORITY_CLASS && SetPriorityClass(h,prio)) s.set=prio;
  DWORD_PTR pa,sa;
  if(game&&(flags&4)&&GetProcessAffinityMask(h,&pa,&sa)&&pa==sa){
    DWORD len=0; GetLogicalProcessorInformationEx(RelationProcessorCore,0,&len);
    std::vector<BYTE> b(len);
    if(GetLogicalProcessorInformationEx(RelationProcessorCore,(PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)b.data(),&len)){
      BYTE best=0; DWORD_PTR mask=0; int idx=0,count=0;
      for(DWORD o=0;o<len;){ auto c=(PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)&b[o];
        if(c->Processor.EfficiencyClass>best) best=c->Processor.EfficiencyClass; o+=c->Size; }
      for(DWORD o=0;o<len;idx++){ auto c=(PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)&b[o];
        KAFFINITY k=c->Processor.GroupMask[0].Mask;
        if(idx && c->Processor.EfficiencyClass==best && c->Processor.GroupMask[0].Group==0){ mask|=k&(~k+1); count++; }
        o+=c->Size; }
      if(count>=4 && SetProcessAffinityMask(h,mask&sa)) s.aff=pa;
    }
  }
  saved.push_back(s); CloseHandle(h);
}

bool Scan(bool apply,bool background){
  bool found=false;
  std::wstring list=L";"+std::wstring(games)+L";"; CharLowerW(&list[0]);
  HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
  PROCESSENTRY32W e={sizeof e};
  for(BOOL ok=Process32FirstW(snap,&e);ok;ok=Process32NextW(snap,&e)){
    CharLowerW(e.szExeFile);
    std::wstring n=L";"+std::wstring(e.szExeFile)+L";";
    bool game=list.find(n)!=std::wstring::npos;
    found|=game;
    if(!apply)continue;
    if(game) Touch(e.th32ProcessID,HIGH_PRIORITY_CLASS,true);
    else if(background){
      if((flags&2)&&wcsstr(L";chrome.exe;msedge.exe;firefox.exe;discord.exe;steamwebhelper.exe;epicgameslauncher.exe;onedrive.exe;",n.c_str()))
        Touch(e.th32ProcessID,BELOW_NORMAL_PRIORITY_CLASS,false);
      if((flags&64)&&wcsstr(L";gamebar.exe;gamebarftserver.exe;",n.c_str())){
        HANDLE h=OpenProcess(PROCESS_TERMINATE,FALSE,e.th32ProcessID);
        if(h){TerminateProcess(h,0);CloseHandle(h);}
      }
    }
  }
  CloseHandle(snap); return found;
}

// stop=true: para só o que está rodando. stop=false: religa só o que este app parou.
void Services(bool stop){
  SC_HANDLE m=OpenSCManagerW(0,0,SC_MANAGER_CONNECT); if(!m)return;
  if(stop){
    for(auto name:{L"SysMain",L"WSearch",L"wuauserv",L"BITS",L"DoSvc"}){
      SC_HANDLE s=OpenServiceW(m,name,SERVICE_STOP|SERVICE_QUERY_STATUS); if(!s)continue;
      SERVICE_STATUS st;
      if(QueryServiceStatus(s,&st)&&st.dwCurrentState==SERVICE_RUNNING&&ControlService(s,SERVICE_CONTROL_STOP,&st)) stopped.push_back(name);
      CloseServiceHandle(s);
    }
  } else {
    for(auto&n:stopped){ SC_HANDLE s=OpenServiceW(m,n.c_str(),SERVICE_START); if(s){StartServiceW(s,0,0);CloseServiceHandle(s);} }
    stopped.clear();
  }
  CloseServiceHandle(m);
}

void Apply(){
  active=true;
  if(flags&1) Purge();
  if(flags&8) Services(true);
  ULONG mn,mx,cur;
  if((flags&16)&&qTimer&&sTimer&&qTimer(&mn,&mx,&cur)>=0&&cur>5000) timerSet=sTimer(5000,TRUE,&cur)>=0;
  if(flags&32){
    typedef BOOL(WINAPI*Flush)();
    Flush f=(Flush)GetProcAddress(LoadLibraryW(L"dnsapi.dll"),"DnsFlushResolverCache"); if(f)f();
  }
  Scan(true,true);
}
void Restore(){
  if(!active)return;
  for(auto&s:saved){
    HANDLE h=OpenProcess(PROCESS_SET_INFORMATION|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,s.pid); if(!h)continue;
    if(s.set&&GetPriorityClass(h)==s.set) SetPriorityClass(h,NORMAL_PRIORITY_CLASS);
    if(s.aff) SetProcessAffinityMask(h,s.aff);
    CloseHandle(h);
  }
  saved.clear(); Services(false);
  ULONG cur; if(timerSet) sTimer(5000,FALSE,&cur);
  timerSet=false; active=false;
}

ULONGLONG Wipe(const std::wstring&dir){
  ULONGLONG total=0; WIN32_FIND_DATAW f;
  HANDLE h=FindFirstFileW((dir+L"\\*").c_str(),&f); if(h==INVALID_HANDLE_VALUE)return 0;
  do{
    if(!wcscmp(f.cFileName,L".")||!wcscmp(f.cFileName,L".."))continue;
    if(f.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)continue; // nunca segue atalhos de pasta
    std::wstring p=dir+L"\\"+f.cFileName;
    if(f.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){ total+=Wipe(p); RemoveDirectoryW(p.c_str()); }
    else if(DeleteFileW(p.c_str())) total+=((ULONGLONG)f.nFileSizeHigh<<32)|f.nFileSizeLow;
  }while(FindNextFileW(h,&f));
  FindClose(h); return total;
}
DWORD WINAPI Clean(LPVOID w){
  const wchar_t* dirs[]={L"%TEMP%",L"%SystemRoot%\\Prefetch",L"%LOCALAPPDATA%\\D3DSCache",L"%LOCALAPPDATA%\\NVIDIA\\DXCache",
    L"%LOCALAPPDATA%\\NVIDIA\\GLCache",L"%LOCALAPPDATA%\\AMD\\DxCache",L"%LOCALAPPDATA%\\AMD\\DxcCache"};
  ULONGLONG total=0; wchar_t p[MAX_PATH];
  for(auto d:dirs){ DWORD n=ExpandEnvironmentStringsW(d,p,MAX_PATH); if(n&&n<=MAX_PATH&&!wcschr(p,L'%')){
    std::wstring s=p; while(!s.empty()&&s.back()==L'\\')s.pop_back(); total+=Wipe(s); } }
  wsprintfW(p,L"%u MB liberados.",(unsigned)(total>>20));
  MessageBoxW((HWND)w,p,L"FidelisOptmizer",MB_ICONINFORMATION); return 0;
}

void Settings(bool save){
  HKEY k; if(RegCreateKeyW(HKEY_CURRENT_USER,L"Software\\FidelisOptmizer",&k))return;
  DWORD n=sizeof flags, g=sizeof games-2;
  if(save){ RegSetValueExW(k,L"flags",0,REG_DWORD,(BYTE*)&flags,n);
    RegSetValueExW(k,L"games",0,REG_SZ,(BYTE*)games,(lstrlenW(games)+1)*2); }
  else { RegQueryValueExW(k,L"flags",0,0,(BYTE*)&flags,&n); RegQueryValueExW(k,L"games",0,0,(BYTE*)games,&g); }
  RegCloseKey(k);
}

void Box(Graphics&g,float x,float y,float w,float h,float r,Color c){
  GraphicsPath p; float d=r*2;
  p.AddArc(x,y,d,d,180,90); p.AddArc(x+w-d,y,d,d,270,90);
  p.AddArc(x+w-d,y+h-d,d,d,0,90); p.AddArc(x,y+h-d,d,d,90,90); p.CloseFigure();
  SolidBrush b(c); g.FillPath(&b,&p);
}
void Text(Graphics&g,const wchar_t*t,float x,float y,float w,float h,float sz,Color c,bool center=false){
  Font f(L"Segoe UI",sz,FontStyleRegular,UnitPixel); SolidBrush b(c); StringFormat s;
  s.SetLineAlignment(StringAlignmentCenter); if(center)s.SetAlignment(StringAlignmentCenter);
  g.DrawString(t,-1,&f,RectF(x,y,w,h),&s,&b);
}
const Color BG(38,38,36),CARD(48,48,46),LINE(74,74,71),ACC(138,135,130),WHITE(255,255,255),DIM(156,154,149);

void Paint(HWND w){
  PAINTSTRUCT ps; HDC dc=BeginPaint(w,&ps); RECT r; GetClientRect(w,&r);
  HDC m=CreateCompatibleDC(dc); HBITMAP bm=CreateCompatibleBitmap(dc,r.right,r.bottom); HGDIOBJ old=SelectObject(m,bm);
  {
    Graphics g(m); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.Clear(BG); g.ScaleTransform(S,S);
    Text(g,L"FidelisOptmizer",62,10,300,40,21,WHITE);
    SolidBrush fill(on?ACC:CARD); Pen ring(on?WHITE:LINE,2), icon(WHITE,4);
    icon.SetStartCap(LineCapRound); icon.SetEndCap(LineCapRound);
    g.FillEllipse(&fill,150,66,84,84); g.DrawEllipse(&ring,150,66,84,84);
    g.DrawArc(&icon,172,90,40,40,-55,290); g.DrawLine(&icon,192,84,192,108);
    Text(g,!on?L"Otimização desligada":active?L"Jogo aberto: modo foco ativo":L"Aguardando o jogo",0,154,384,24,13,WHITE,true);
    Box(g,18,184,348,84,8,CARD);
    const wchar_t* lab[3]={L"RAM",L"Em espera",L"VRAM"};
    double val[3]={ramU,standby,vramU}, max[3]={ramT,ramT,vramT};
    for(int i=0;i<3;i++){
      float y=190.f+i*25; wchar_t t[40];
      swprintf_s(t,L"%.1f / %.1f GB",val[i],max[i]);
      Text(g,lab[i],28,y,80,22,12,DIM); Text(g,t,260,y,104,22,12,WHITE);
      float p=max[i]>0?(float)(val[i]/max[i]):0; if(p>1)p=1;
      Box(g,108,y+8,142,6,3,LINE); if(p>0.05f) Box(g,108,y+8,142*p,6,3,ACC);
    }
    Text(g,L"Jogos (.exe separados por ;)",18,272,340,20,12,DIM);
    Box(g,18,292,348,30,6,CARD);
    for(int i=0;i<7;i++){
      float y=328.f+i*32; bool v=(flags>>i)&1;
      Text(g,NAMES[i],18,y,290,32,13,WHITE);
      Box(g,324,y+6,42,20,10,v?ACC:LINE);
      SolidBrush k(WHITE); g.FillEllipse(&k,v?349.f:327.f,y+9,14.f,14.f);
    }
    for(int i=0;i<2;i++){ Box(g,18.f+i*178,560,170,36,8,LINE); Box(g,19.f+i*178,561,168,34,7,CARD);
      Text(g,i?L"Limpar temp e shaders":L"Limpar RAM agora",18.f+i*178,560,170,36,13,WHITE,true); }
  }
  HICON ic=(HICON)LoadImageW(GetModuleHandleW(0),MAKEINTRESOURCEW(1),IMAGE_ICON,int(36*S),int(36*S),LR_SHARED);
  DrawIconEx(m,int(18*S),int(12*S),ic,int(36*S),int(36*S),0,0,DI_NORMAL);
  BitBlt(dc,0,0,r.right,r.bottom,m,0,0,SRCCOPY);
  SelectObject(m,old); DeleteObject(bm); DeleteDC(m); EndPaint(w,&ps);
}

LRESULT CALLBACK Proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
  static HBRUSH br=CreateSolidBrush(RGB(48,48,46));
  switch(msg){
  case WM_TIMER:{
    Monitor();
    bool found=on&&Scan(false,false);
    if(found&&!active)Apply(); else if(!found)Restore(); else Scan(true,false);
    if(!IsIconic(w))InvalidateRect(w,0,FALSE); return 0; }
  case WM_LBUTTONUP:{
    float x=GET_X_LPARAM(lp)/S,y=GET_Y_LPARAM(lp)/S;
    SetFocus(w);
    if((x-192)*(x-192)+(y-108)*(y-108)<=42*42){ on=!on; if(!on)Restore(); }
    else if(y>=328&&y<552){ Restore(); flags^=1u<<int((y-328)/32); Settings(true); }
    else if(y>=560&&y<596){
      if(x<190) Purge();
      else if(MessageBoxW(w,L"Apagar temporários, Prefetch e cache de shaders?\nFeche os jogos antes. A próxima abertura pode demorar mais.",L"FidelisOptmizer",MB_YESNO|MB_ICONQUESTION)==IDYES)
        CloseHandle(CreateThread(0,0,Clean,w,0,0));
    }
    InvalidateRect(w,0,FALSE); return 0; }
  case WM_COMMAND:
    if(HIWORD(wp)==EN_KILLFOCUS){ Restore(); GetWindowTextW(hEdit,games,511); Settings(true); } return 0;
  case WM_CTLCOLOREDIT: SetTextColor((HDC)wp,RGB(255,255,255)); SetBkColor((HDC)wp,RGB(48,48,46)); return (LRESULT)br;
  case WM_PAINT: Paint(w); return 0;
  case WM_ERASEBKGND: return 1;
  case WM_ENDSESSION: if(wp)Restore(); return 0;
  case WM_DESTROY: Restore(); PostQuitMessage(0); return 0;
  }
  return DefWindowProcW(w,msg,wp,lp);
}

int WINAPI wWinMain(HINSTANCE hi,HINSTANCE,PWSTR,int show){
  CreateMutexW(0,TRUE,L"FidelisOptmizer"); if(GetLastError()==ERROR_ALREADY_EXISTS)return 0;
  SetProcessDPIAware(); HDC dc=GetDC(0); S=GetDeviceCaps(dc,LOGPIXELSX)/96.f; ReleaseDC(0,dc);
  GdiplusStartupInput in; ULONG_PTR tok; GdiplusStartup(&tok,&in,0);
  HMODULE nt=GetModuleHandleW(L"ntdll.dll");
  ntQuery=(SysInfo)GetProcAddress(nt,"NtQuerySystemInformation"); ntSet=(SetSys)GetProcAddress(nt,"NtSetSystemInformation");
  qTimer=(QTimer)GetProcAddress(nt,"NtQueryTimerResolution"); sTimer=(STimer)GetProcAddress(nt,"NtSetTimerResolution");
  Privilege(); Settings(false);
  PdhOpenQueryW(0,0,&query); PdhAddEnglishCounterW(query,L"\\GPU Adapter Memory(*)\\Dedicated Usage",0,&counter);
  IDXGIFactory*f; if(SUCCEEDED(CreateDXGIFactory(__uuidof(IDXGIFactory),(void**)&f))){
    IDXGIAdapter*a; for(UINT i=0;f->EnumAdapters(i,&a)==S_OK;i++){ DXGI_ADAPTER_DESC d; a->GetDesc(&d);
      if(d.DedicatedVideoMemory/GB>vramT)vramT=d.DedicatedVideoMemory/GB; a->Release(); } f->Release(); }
  WNDCLASSW c={0}; c.lpfnWndProc=Proc; c.hInstance=hi; c.hIcon=LoadIconW(hi,MAKEINTRESOURCEW(1));
  c.hCursor=LoadCursorW(0,IDC_ARROW); c.lpszClassName=L"FidelisOpt"; RegisterClassW(&c);
  DWORD st=WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
  RECT r={0,0,int(384*S),int(610*S)}; AdjustWindowRect(&r,st,FALSE);
  HWND w=CreateWindowW(c.lpszClassName,L"FidelisOptmizer",st,CW_USEDEFAULT,0,r.right-r.left,r.bottom-r.top,0,0,hi,0);
  BOOL dark=TRUE; DwmSetWindowAttribute(w,20,&dark,sizeof dark);
  hEdit=CreateWindowW(L"EDIT",games,WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,int(28*S),int(298*S),int(328*S),int(19*S),w,0,hi,0);
  SendMessageW(hEdit,WM_SETFONT,(WPARAM)CreateFontW(-int(13*S),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI"),TRUE);
  SetTimer(w,1,2000,0); Monitor(); ShowWindow(w,show);
  MSG m; while(GetMessageW(&m,0,0,0)>0){ TranslateMessage(&m); DispatchMessageW(&m); }
  GdiplusShutdown(tok); return 0;
}
