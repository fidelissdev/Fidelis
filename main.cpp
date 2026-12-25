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
#pragma comment(lib,"comdlg32.lib")
struct Profile { wchar_t path[260]; wchar_t kill[256]; DWORD flags; };
std::vector<Profile> prof; int sel=0,cur=-1,tab=0,pressed=0;
DWORD cfg[3]={115,80,1}; // áreas, limite %, automático
DWORD flags=0; bool on=true,active=false,timerSet=false; wchar_t note[80]=L"";
float S=1;
double ramT=1,ramU=0,standby=0,vramT=0,vramU=0; ULONGLONG lastPurge=0;
PDH_HQUERY query; PDH_HCOUNTER counter;
const double GB=1073741824.0;

void Privilege(){
  HANDLE t;
  if(!OpenProcessToken(GetCurrentProcess(),TOKEN_ADJUST_PRIVILEGES,&t))return;
  for(auto n:{L"SeProfileSingleProcessPrivilege",L"SeIncreaseQuotaPrivilege"}){
    TOKEN_PRIVILEGES p={1};
    LookupPrivilegeValueW(0,n,&p.Privileges[0].Luid);
    p.Privileges[0].Attributes=SE_PRIVILEGE_ENABLED;
    AdjustTokenPrivileges(t,FALSE,&p,0,0,0);
  }
  CloseHandle(t);
}
int Purge(){
  if(!ntSet)return 0;
  MEMORYSTATUSEX a={sizeof a},b={sizeof b}; GlobalMemoryStatusEx(&a);
  DWORD r=cfg[0]; int c;
  if(r&1){c=2;ntSet(80,&c,sizeof c);}                 // working sets
  if(r&2) SetSystemFileCacheSize((SIZE_T)-1,(SIZE_T)-1,0);
  if(r&4){c=3;ntSet(80,&c,sizeof c);}                 // lista modificada
  if(r&8){c=4;ntSet(80,&c,sizeof c);}                 // standby
  if(r&16){c=5;ntSet(80,&c,sizeof c);}                // standby prioridade 0
  if(r&32) ntSet(155,0,0);                            // cache do registro
  if(r&64){ struct{HANDLE h;ULONG_PTR p;ULONG f;} x={0}; ntSet(130,&x,sizeof x); }
  lastPurge=GetTickCount64(); GlobalMemoryStatusEx(&b);
  return b.ullAvailPhys>a.ullAvailPhys?(int)((b.ullAvailPhys-a.ullAvailPhys)>>20):0;
}

void Monitor(){
  MEMORYSTATUSEX m={sizeof m}; GlobalMemoryStatusEx(&m);
  ramT=m.ullTotalPhys/GB; ramU=(m.ullTotalPhys-m.ullAvailPhys)/GB;
  if(on&&cfg[2]&&m.dwMemoryLoad>=cfg[1]&&GetTickCount64()-lastPurge>60000) Purge();
  ULONG_PTR l[22]={0};
  if(ntQuery && ntQuery(80,l,sizeof l,0)>=0){
    SYSTEM_INFO si; GetSystemInfo(&si);
    double pg=si.dwPageSize, sb=0; for(int i=5;i<13;i++) sb+=(double)l[i];
    standby=sb*pg/GB;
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

const wchar_t* Base(const wchar_t*p){ const wchar_t*b=wcsrchr(p,L'\\'); return b?b+1:p; }
int Scan(bool apply,bool background){
  int found=-1;
  HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
  PROCESSENTRY32W e={sizeof e};
  for(BOOL ok=Process32FirstW(snap,&e);ok;ok=Process32NextW(snap,&e)){
    CharLowerW(e.szExeFile);
    std::wstring n=L";"+std::wstring(e.szExeFile)+L";";
    bool game=false;
    for(int i=0;i<(int)prof.size();i++) if(!_wcsicmp(e.szExeFile,Base(prof[i].path))){
      if(found<0||i==cur) found=i; if(i==cur) game=true; }
    if(!apply)continue;
    if(game){ Touch(e.th32ProcessID,HIGH_PRIORITY_CLASS,true); continue; }
    if(!background)continue;
    std::wstring k=prof[cur].kill; CharLowerW(&k[0]);
    bool close=((flags&128)&&k.find(n)!=std::wstring::npos) ||
      ((flags&64)&&wcsstr(L";gamebar.exe;gamebarftserver.exe;",n.c_str()));
    if(close){
      HANDLE h=OpenProcess(PROCESS_TERMINATE,FALSE,e.th32ProcessID);
      if(h){TerminateProcess(h,0);CloseHandle(h);}
    } else if((flags&2)&&wcsstr(L";chrome.exe;msedge.exe;firefox.exe;discord.exe;steamwebhelper.exe;epicgameslauncher.exe;onedrive.exe;",n.c_str()))
      Touch(e.th32ProcessID,BELOW_NORMAL_PRIORITY_CLASS,false);
  }
  CloseHandle(snap); return found;
}
// Grava os serviços parados, para religar mesmo se o app fechar à força.
void SaveStopped(){
  std::wstring m; for(auto&n:stopped){ m+=n; m+=L'\0'; } m+=L'\0';
  RegSetKeyValueW(HKEY_CURRENT_USER,L"Software\\FidelisOptmizer",L"stopped",REG_MULTI_SZ,m.c_str(),(DWORD)m.size()*2);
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
  SaveStopped();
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
  saved.clear(); Services(false); cur=-1;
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
  const wchar_t* key=L"Software\\FidelisOptmizer";
  if(save){
    RegSetKeyValueW(HKEY_CURRENT_USER,key,L"cfg",REG_BINARY,cfg,sizeof cfg);
    RegSetKeyValueW(HKEY_CURRENT_USER,key,L"profiles",REG_BINARY,prof.data(),DWORD(prof.size()*sizeof(Profile)));
    return;
  }
  DWORD n=sizeof cfg; RegGetValueW(HKEY_CURRENT_USER,key,L"cfg",RRF_RT_REG_BINARY,0,cfg,&n);
  n=0; if(!RegGetValueW(HKEY_CURRENT_USER,key,L"profiles",RRF_RT_REG_BINARY,0,0,&n)&&n){
    prof.resize(n/sizeof(Profile)); RegGetValueW(HKEY_CURRENT_USER,key,L"profiles",RRF_RT_REG_BINARY,0,prof.data(),&n); }
  wchar_t m[512]={0}; n=sizeof m-4;
  if(!RegGetValueW(HKEY_CURRENT_USER,key,L"stopped",RRF_RT_REG_MULTI_SZ,0,m,&n))
    for(wchar_t*p=m;*p;p+=lstrlenW(p)+1) stopped.push_back(p);
}
bool Pick(HWND w,wchar_t*out){
  OPENFILENAMEW o={sizeof o}; o.hwndOwner=w; o.lpstrFilter=L"Programas (*.exe)\0*.exe\0";
  o.lpstrFile=out; o.nMaxFile=260; o.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
  return GetOpenFileNameW(&o)!=0;
}
void Toast(HWND w,const wchar_t*t){ wcscpy_s(note,t); SetTimer(w,2,4000,0); InvalidateRect(w,0,FALSE); UpdateWindow(w); }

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

struct Hit{ RectF r; int id; };
std::vector<Hit> hits;
void Btn(Graphics&g,int id,float x,float y,float w,float h,const wchar_t*t){
  Box(g,x,y,w,h,8,LINE); Box(g,x+1,y+1,w-2,h-2,7,pressed==id?ACC:CARD);
  Text(g,t,x,y+(pressed==id?1:0),w,h,13,WHITE,true); hits.push_back({RectF(x,y,w,h),id});
}
void Tog(Graphics&g,int id,float y,const wchar_t*t,bool v){
  Text(g,t,18,y,300,28,13,WHITE); Box(g,324,y+4,42,20,10,v?ACC:LINE);
  SolidBrush k(WHITE); g.FillEllipse(&k,v?349.f:327.f,y+7,14.f,14.f); hits.push_back({RectF(18,y,348,28),id});
}
void Paint(HWND w){
  PAINTSTRUCT ps; HDC dc=BeginPaint(w,&ps); RECT r; GetClientRect(w,&r);
  HDC m=CreateCompatibleDC(dc); HBITMAP bm=CreateCompatibleBitmap(dc,r.right,r.bottom); HGDIOBJ old=SelectObject(m,bm);
  {
    Graphics g(m); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.Clear(BG); g.ScaleTransform(S,S); hits.clear(); wchar_t t[300];
    Text(g,L"FidelisOptmizer",62,10,240,40,20,WHITE);
    Btn(g,1,306,16,60,28,on?L"Ligado":L"Desl.");
    Btn(g,2,18,58,170,30,tab==0?L"● Memória":L"Memória");
    Btn(g,3,196,58,170,30,tab==1?L"● Jogos":L"Jogos");
    if(tab==0){
      const wchar_t* lab[3]={L"RAM",L"Em espera",L"VRAM"};
      double val[3]={ramU,standby,vramU}, mx[3]={ramT,ramT,vramT};
      for(int i=0;i<3;i++){
        float y=98.f+i*26, p=mx[i]>0?(float)(val[i]/mx[i]):0; if(p>1)p=1;
        swprintf_s(t,L"%.1f GB (%d%%)",val[i],int(p*100));
        Text(g,lab[i],18,y,80,22,12,DIM); Text(g,t,262,y,110,22,12,WHITE);
        Box(g,100,y+8,152,6,3,LINE); if(p>0.05f) Box(g,100,y+8,152*p,6,3,ACC);
      }
      const wchar_t* a[7]={L"Memória dos processos (working set)",L"Cache de arquivos do sistema",L"Lista de páginas modificadas",
        L"Standby List completa",L"Standby de baixa prioridade",L"Cache do registro",L"Combinar listas de memória"};
      for(int i=0;i<7;i++) Tog(g,10+i,184.f+i*28,a[i],(cfg[0]>>i)&1);
      Tog(g,20,392,L"Limpar automaticamente",cfg[2]!=0);
      swprintf_s(t,L"Limpar quando o uso chegar a %u%%",cfg[1]); Text(g,t,18,428,240,30,13,WHITE);
      Btn(g,21,270,428,44,30,L"−"); Btn(g,22,322,428,44,30,L"+");
      Btn(g,23,18,470,348,40,L"Limpar RAM agora (Ctrl+F1)");
    } else {
      bool has=!prof.empty(); if(sel>=(int)prof.size())sel=0;
      Text(g,active?L"Jogo aberto: perfil aplicado":L"Aguardando o jogo",18,92,348,22,12,DIM,true);
      Btn(g,30,18,118,36,30,L"‹"); Btn(g,31,330,118,36,30,L"›");
      Text(g,has?Base(prof[sel].path):L"Nenhum jogo adicionado",58,118,268,30,14,WHITE,true);
      Btn(g,32,18,154,170,30,L"Adicionar jogo (.exe)"); Btn(g,33,196,154,170,30,L"Remover jogo");
      if(has){
        const wchar_t* a[8]={L"Limpar RAM ao abrir",L"Prioridade: jogo alta, fundo baixa",L"Usar núcleos físicos, sem o 0",
          L"Pausar serviços e Windows Update",L"Timer de 0,5 ms",L"Limpar DNS",L"Fechar Xbox Game Bar",L"Fechar os processos da lista"};
        for(int i=0;i<8;i++) Tog(g,40+i,192.f+i*28,a[i],(prof[sel].flags>>i)&1);
        swprintf_s(t,L"Fechar: %s",prof[sel].kill[1]?prof[sel].kill+1:L"(lista vazia)");
        Text(g,t,18,422,348,28,12,DIM);
        Btn(g,34,18,454,170,30,L"Programas a fechar"); Btn(g,35,196,454,170,30,L"Esvaziar lista");
      }
      Btn(g,36,18,498,348,32,L"Limpar temp e shaders");
    }
    Btn(g,37,18,544,348,36,L"Reverter todas as alterações");
    Text(g,note,0,584,384,22,12,WHITE,true);
  }
  HICON ic=(HICON)LoadImageW(GetModuleHandleW(0),MAKEINTRESOURCEW(1),IMAGE_ICON,int(36*S),int(36*S),LR_SHARED);
  DrawIconEx(m,int(18*S),int(12*S),ic,int(36*S),int(36*S),0,0,DI_NORMAL);
  BitBlt(dc,0,0,r.right,r.bottom,m,0,0,SRCCOPY);
  SelectObject(m,old); DeleteObject(bm); DeleteDC(m); EndPaint(w,&ps);
}
void Clear(HWND w){ Toast(w,L"Limpando..."); wchar_t t[80]; swprintf_s(t,L"✓ %d MB liberados",Purge()); Monitor(); Toast(w,t); }

void Apps(HWND w){
  const wchar_t* app[][2]={{L"Google Chrome",L"chrome.exe"},{L"Microsoft Edge",L"msedge.exe"},{L"Firefox",L"firefox.exe"},
    {L"Opera / Opera GX",L"opera.exe"},{L"Brave",L"brave.exe"},{L"Discord (encerra a voz)",L"discord.exe"},{L"Spotify",L"spotify.exe"},
    {L"Microsoft Teams",L"ms-teams.exe"},{L"OneDrive (pausa a sincronização)",L"onedrive.exe"},
    {L"Epic Games Launcher (não use em jogos da Epic)",L"epicgameslauncher.exe"},{L"Adobe Creative Cloud",L"creative cloud.exe"},
    {L"Wallpaper Engine",L"wallpaper64.exe"}};
  std::wstring list=prof[sel].kill; CharLowerW(&list[0]);
  HMENU menu=CreatePopupMenu(); int n=ARRAYSIZE(app);
  for(int i=0;i<n;i++) AppendMenuW(menu,list.find(L";"+std::wstring(app[i][1])+L";")!=std::wstring::npos?MF_CHECKED:0,i+1,app[i][0]);
  AppendMenuW(menu,MF_SEPARATOR,0,0); AppendMenuW(menu,0,100,L"Outro programa (.exe)...");
  POINT p; GetCursorPos(&p);
  int c=TrackPopupMenu(menu,TPM_RETURNCMD,p.x,p.y,0,w,0); DestroyMenu(menu);
  if(!c)return;
  std::wstring name;
  if(c==100){ wchar_t f[260]=L""; if(!Pick(w,f))return; name=Base(f); CharLowerW(&name[0]); }
  else name=app[c-1][1];
  std::wstring key=L";"+name+L";";
  if(wcsstr(L";explorer.exe;winlogon.exe;csrss.exe;lsass.exe;services.exe;svchost.exe;dwm.exe;smss.exe;wininit.exe;taskmgr.exe;conhost.exe;fontdrvhost.exe;fidelisoptmizer.exe;",key.c_str())){
    Toast(w,L"Processo do sistema: não pode ser fechado"); return; }
  size_t at=list.find(key);
  if(at!=std::wstring::npos){ std::wstring k=prof[sel].kill; k.erase(at,name.size()+1); wcscpy_s(prof[sel].kill,k.c_str()); Toast(w,L"✓ Removido da lista"); }
  else if(list.size()+name.size()<254){ wcscat_s(prof[sel].kill,(name+L";").c_str()); Toast(w,L"✓ Será fechado ao abrir o jogo"); }
}

void Click(HWND w,int id){
  int n=(int)prof.size();
  if(id==1){ on=!on; if(!on)Restore(); }
  else if(id==2||id==3) tab=id-2;
  else if(id>=10&&id<17) cfg[0]^=1u<<(id-10);
  else if(id==20) cfg[2]=!cfg[2];
  else if(id==21&&cfg[1]>40) cfg[1]-=5;
  else if(id==22&&cfg[1]<95) cfg[1]+=5;
  else if(id==23) Clear(w);
  else if(id==30&&n) sel=(sel+n-1)%n;
  else if(id==31&&n) sel=(sel+1)%n;
  else if(id==32){ Profile p={L"",L";",0xFB}; if(Pick(w,p.path)){ Restore(); prof.push_back(p); sel=n; Toast(w,L"✓ Perfil criado"); } }
  else if(id==33&&n){ Restore(); prof.erase(prof.begin()+sel); sel=0; Toast(w,L"✓ Jogo removido"); }
  else if(id==34&&n){ Restore(); Apps(w); }
  else if(id==35&&n){ wcscpy_s(prof[sel].kill,L";"); Toast(w,L"✓ Lista esvaziada"); }
  else if(id==36){ if(MessageBoxW(w,L"Apagar temporários, Prefetch e cache de shaders?",L"FidelisOptmizer",MB_YESNO|MB_ICONQUESTION)==IDYES){
      CloseHandle(CreateThread(0,0,Clean,w,0,0)); Toast(w,L"Limpando arquivos..."); } }
  else if(id==37){ on=false; Restore(); Services(false); Toast(w,L"✓ Alterações revertidas. Otimização desligada."); }
  else if(id>=40&&id<48&&n){ Restore(); prof[sel].flags^=1u<<(id-40); }
  Settings(true);
}

LRESULT CALLBACK Proc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
  switch(msg){
  case WM_TIMER:{
    if(wp==2){ KillTimer(w,2); note[0]=0; InvalidateRect(w,0,FALSE); return 0; }
    Monitor();
    int f=on?Scan(false,false):-1;
    if(active&&f!=cur) Restore();
    if(f>=0){ if(!active){ cur=f; flags=prof[f].flags; Apply(); } else Scan(true,false); }
    if(!IsIconic(w))InvalidateRect(w,0,FALSE); return 0; }
  case WM_LBUTTONDOWN: case WM_LBUTTONUP:{
    float x=GET_X_LPARAM(lp)/S,y=GET_Y_LPARAM(lp)/S; int id=0;
    for(auto&h:hits) if(h.r.Contains(x,y)) id=h.id;
    if(msg==WM_LBUTTONDOWN){ pressed=id; SetCapture(w); }
    else { bool same=id&&id==pressed; pressed=0; ReleaseCapture(); if(same)Click(w,id); }
    InvalidateRect(w,0,FALSE); return 0; }
  case WM_HOTKEY: Clear(w); return 0;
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
  Services(false); RegisterHotKey(w,1,MOD_CONTROL,VK_F1);
  SetTimer(w,1,2000,0); Monitor(); ShowWindow(w,show);
  MSG m; while(GetMessageW(&m,0,0,0)>0){ TranslateMessage(&m); DispatchMessageW(&m); }
  GdiplusShutdown(tok); return 0;
}
