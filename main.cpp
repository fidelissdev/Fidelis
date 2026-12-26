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

struct Saved { DWORD pid,set; DWORD_PTR aff; bool io,eco; };
std::vector<Saved> saved;
std::vector<std::wstring> stopped;
#pragma comment(lib,"comdlg32.lib")
#include <shellapi.h>
#pragma comment(lib,"shell32.lib")
struct Profile { wchar_t path[260]; wchar_t kill[256]; DWORD flags; };
std::vector<Profile> prof; int sel=0,cur=-1,tab=0,pressed=0,sub1=0,sub2=0;
DWORD cfg[11]={114,80,1,90,90,0,0x1FF,0x1FF,0x1F,0x7F,3};
wchar_t exc[1024]=L";", lowX[1024]=L";", ecoX[1024]=L";"; // exceções e apps adicionados
bool Protected(const std::wstring&n);
const wchar_t* APPS[9]={L"chrome.exe",L"msedge.exe",L"firefox.exe",L"opera.exe",L"brave.exe",L"discord.exe",L"spotify.exe",L"epicgameslauncher.exe",L"onedrive.exe"}; // áreas, limite %, automático
DWORD flags=0; bool on=true,active=false,timerSet=false; wchar_t note[80]=L"";
float S=1;
double ramT=1,ramU=0,standby=0,vramT=0,vramU=0; ULONGLONG lastPurge=0;
PDH_HQUERY query; PDH_HCOUNTER counter;
const double GB=1073741824.0;

#include <powrprof.h>
#include <psapi.h>
#pragma comment(lib,"powrprof.lib")
#pragma comment(lib,"psapi.lib")
double pfT=0,pfU=0,cacheT=0,cacheU=0;
const wchar_t *APP=L"Software\\FidelisOptmizer", *GM=L"Software\\Microsoft\\GameBar",
 *GPU=L"SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers",
 *LAYERS=L"Software\\Microsoft\\Windows NT\\CurrentVersion\\AppCompatFlags\\Layers";
BOOL CALLBACK PageFile(LPVOID,PENUM_PAGE_FILE_INFORMATION i,LPCWSTR){
  SYSTEM_INFO si; GetSystemInfo(&si); double k=si.dwPageSize/1073741824.0;
  pfT+=i->TotalSize*k; pfU+=i->TotalInUse*k; return TRUE;
}
DWORD Read(HKEY r,const wchar_t*k,const wchar_t*v,DWORD def){
  DWORD d=def,n=4; RegGetValueW(r,k,v,RRF_RT_REG_DWORD,0,&d,&n); return d; }
void Change(HKEY r,const wchar_t*k,const wchar_t*v,const wchar_t*bak,DWORD val){
  if(Read(HKEY_CURRENT_USER,APP,bak,0xFFFFFFF0)==0xFFFFFFF0){ DWORD o=Read(r,k,v,0xFFFFFFF1);
    RegSetKeyValueW(HKEY_CURRENT_USER,APP,bak,REG_DWORD,&o,4); }
  RegSetKeyValueW(r,k,v,REG_DWORD,&val,4);
}
void Undo(HKEY r,const wchar_t*k,const wchar_t*v,const wchar_t*bak){
  DWORD o=Read(HKEY_CURRENT_USER,APP,bak,0xFFFFFFF0); if(o==0xFFFFFFF0)return;
  if(o==0xFFFFFFF1) RegDeleteKeyValueW(r,k,v); else RegSetKeyValueW(r,k,v,REG_DWORD,&o,4);
  RegDeleteKeyValueW(HKEY_CURRENT_USER,APP,bak);
}
const wchar_t* PUSH=L"Software\\Microsoft\\Windows\\CurrentVersion\\PushNotifications";
void ToastBack(){ Undo(HKEY_CURRENT_USER,PUSH,L"ToastEnabled",L"bakToast"); }
const GUID HIGH={0x8c5e7fda,0xe8bf,0x4a96,{0x9a,0x85,0xa6,0xe2,0x3a,0x8c,0x63,0x5c}};
const GUID ULTI={0xe9a42b02,0xd5df,0x448d,{0xaa,0x00,0x03,0xf1,0x47,0x49,0xeb,0x61}};
void PlanOn(){
  GUID*c; if(PowerGetActiveScheme(0,&c))return; GUID g[2]={*c,ULTI}; LocalFree(c);
  if(!memcmp(&g[0],&HIGH,16)||!memcmp(&g[0],&ULTI,16))return;
  if(PowerSetActiveScheme(0,&g[1])){ g[1]=HIGH; if(PowerSetActiveScheme(0,&g[1]))return; }
  RegSetKeyValueW(HKEY_CURRENT_USER,APP,L"plan",REG_BINARY,g,sizeof g);
}
void PlanBack(){
  GUID g[2],*c; DWORD n=sizeof g;
  if(RegGetValueW(HKEY_CURRENT_USER,APP,L"plan",RRF_RT_REG_BINARY,0,g,&n))return;
  if(!PowerGetActiveScheme(0,&c)){ if(!memcmp(c,&g[1],16)) PowerSetActiveScheme(0,&g[0]); LocalFree(c); }
  RegDeleteKeyValueW(HKEY_CURRENT_USER,APP,L"plan");
}
void IoPrio(HANDLE h,ULONG from,ULONG to,bool*done){
  typedef LONG(NTAPI*Q)(HANDLE,int,PVOID,ULONG,PULONG); typedef LONG(NTAPI*W)(HANDLE,int,PVOID,ULONG);
  HMODULE nt=GetModuleHandleW(L"ntdll.dll");
  Q q=(Q)GetProcAddress(nt,"NtQueryInformationProcess"); W w=(W)GetProcAddress(nt,"NtSetInformationProcess");
  ULONG v=0; if(q&&w&&q(h,33,&v,4,0)>=0&&v==from&&w(h,33,&to,4)>=0&&done)*done=true;
}
// NVAPI: del = volta ao padrão. old != 0: guarda o valor anterior e pula se já for o desejado.
bool Nv(unsigned id,DWORD val,bool del,DWORD*old){
  HMODULE dll=LoadLibraryW(L"nvapi64.dll"); if(!dll)return false;
  typedef void*(*QI)(unsigned); QI qi=(QI)GetProcAddress(dll,"nvapi_QueryInterface"); if(!qi)return false;
  typedef int(*F0)(); typedef int(*F1)(void*); typedef int(*F2)(void*,void*); typedef int(*F3)(void*,void*,void*);
  typedef int(*FD)(void*,void*,unsigned); typedef int(*FG)(void*,void*,unsigned,void*);
  void *se=0,*pr=0; static DWORD d[3080];
  if(((F0)qi(0x0150E828))()||((F1)qi(0x0694D52E))(&se))return false;
  bool ok=!((F1)qi(0x375DBD6B))(se)&&!((F2)qi(0xDA8466A0))(se,&pr);
  if(ok&&old){ memset(d,0,sizeof d); d[0]=0x13020; *old=0xFFFFFFFF;
    if(!((FG)qi(0x73BF8338))(se,pr,id,d)&&d[1027]==0){ if(d[2055]==val) ok=false; else *old=d[2055]; } }
  if(ok){
    if(del) ((FD)qi(0xE4A26362))(se,pr,id);
    else { memset(d,0,sizeof d); d[0]=0x13020; d[1025]=id; d[2055]=val; ok=!((F3)qi(0x577DD202))(se,pr,d); }
    ok=ok&&!((F1)qi(0xFCBC7E14))(se);
  }
  ((F1)qi(0xDAD9CFF8))(se); return ok;
}
bool NvCache(DWORD mb){ return Nv(0x00AC8497,mb,mb==0,0); }
void GpuOn(){ DWORD o; if(Nv(0x1057EB71,1,false,&o)) RegSetKeyValueW(HKEY_CURRENT_USER,APP,L"gpu",REG_DWORD,&o,4); }
void GpuBack(){
  DWORD o=Read(HKEY_CURRENT_USER,APP,L"gpu",0xFFFFFFF0); if(o==0xFFFFFFF0)return;
  if(Nv(0x1057EB71,o,o==0xFFFFFFFF,0)) RegDeleteKeyValueW(HKEY_CURRENT_USER,APP,L"gpu");
}
// Core Parking: mínimo de núcleos ativos = 100% no plano atual.
const GUID CPU_SUB={0x54533251,0x82be,0x4824,{0x96,0xc1,0x47,0xb6,0x0b,0x74,0x0d,0x00}};
const GUID CPU_PARK={0x0cc5b647,0xc1df,0x4637,{0x89,0x1a,0xde,0xc3,0x5c,0x31,0x85,0x83}};
struct Park{ GUID plan; DWORD old; };
void ParkOn(){
  GUID*c; if(PowerGetActiveScheme(0,&c))return; Park p={*c,100}; LocalFree(c);
  if(PowerReadACValueIndex(0,&p.plan,&CPU_SUB,&CPU_PARK,&p.old)||p.old>=100)return;
  if(PowerWriteACValueIndex(0,&p.plan,&CPU_SUB,&CPU_PARK,100))return;
  PowerSetActiveScheme(0,&p.plan);
  RegSetKeyValueW(HKEY_CURRENT_USER,APP,L"park",REG_BINARY,&p,sizeof p);
}
void ParkBack(){
  Park p; DWORD n=sizeof p,v=0; if(RegGetValueW(HKEY_CURRENT_USER,APP,L"park",RRF_RT_REG_BINARY,0,&p,&n))return;
  if(!PowerReadACValueIndex(0,&p.plan,&CPU_SUB,&CPU_PARK,&v)&&v==100){
    PowerWriteACValueIndex(0,&p.plan,&CPU_SUB,&CPU_PARK,p.old);
    GUID*c; if(!PowerGetActiveScheme(0,&c)){ PowerSetActiveScheme(0,c); LocalFree(c); } }
  RegDeleteKeyValueW(HKEY_CURRENT_USER,APP,L"park");
}
// Ajuste por executável no registro. Se o usuário já tiver um valor, ele é mantido.
void AppReg(Profile&p,HWND w,bool enable,const wchar_t*key,const wchar_t*val,DWORD bit){
  if(enable){
    DWORD n=0; if(!RegGetValueW(HKEY_CURRENT_USER,key,p.path,RRF_RT_REG_SZ,0,0,&n)){
      MessageBoxW(w,L"Este jogo já tem essa configuração no Windows. Ela foi mantida.",L"FidelisOptimizer",0); return; }
    if(!RegSetKeyValueW(HKEY_CURRENT_USER,key,p.path,REG_SZ,val,(lstrlenW(val)+1)*2)) p.flags|=bit;
  } else { RegDeleteKeyValueW(HKEY_CURRENT_USER,key,p.path); p.flags&=~bit; }
}
void Fso(Profile&p,HWND w,bool e){ AppReg(p,w,e,LAYERS,L"~ DISABLEDXMAXIMIZEDWINDOWEDMODE",512); }
void Dgpu(Profile&p,HWND w,bool e){ AppReg(p,w,e,L"Software\\Microsoft\\DirectX\\UserGpuPreferences",L"GpuPreference=2;",16384); }

void Privilege(){
  HANDLE t;
  if(!OpenProcessToken(GetCurrentProcess(),TOKEN_ADJUST_PRIVILEGES,&t))return;
  for(auto n:{L"SeProfileSingleProcessPrivilege",L"SeIncreaseQuotaPrivilege",L"SeIncreaseBasePriorityPrivilege"}){
    TOKEN_PRIVILEGES p={1};
    LookupPrivilegeValueW(0,n,&p.Privileges[0].Luid);
    p.Privileges[0].Attributes=SE_PRIVILEGE_ENABLED;
    AdjustTokenPrivileges(t,FALSE,&p,0,0,0);
  }
  CloseHandle(t);
}
// Cache de arquivos modificados: grava os dados pendentes de cada volume.
void FlushVolumes(){
  wchar_t v[MAX_PATH]; HANDLE f=FindFirstVolumeW(v,MAX_PATH); if(f==INVALID_HANDLE_VALUE)return;
  do{ size_t n=wcslen(v); if(n&&v[n-1]==L'\\')v[n-1]=0;
    HANDLE h=CreateFileW(v,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,0,0);
    if(h!=INVALID_HANDLE_VALUE){ FlushFileBuffers(h); CloseHandle(h); }
  }while(FindNextVolumeW(f,v,MAX_PATH));
  FindVolumeClose(f);
}
void EmptyExcept(){
  HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0); PROCESSENTRY32W e={sizeof e};
  for(BOOL ok=Process32FirstW(snap,&e);ok;ok=Process32NextW(snap,&e)){
    CharLowerW(e.szExeFile); if(Protected(L";"+std::wstring(e.szExeFile)+L";"))continue;
    HANDLE h=OpenProcess(PROCESS_SET_QUOTA|PROCESS_QUERY_LIMITED_INFORMATION,FALSE,e.th32ProcessID);
    if(h){ EmptyWorkingSet(h); CloseHandle(h); }
  }
  CloseHandle(snap);
}
int Purge(){
  if(!ntSet)return 0;
  MEMORYSTATUSEX a={sizeof a},b={sizeof b}; GlobalMemoryStatusEx(&a);
  DWORD r=cfg[0]; int c;
  if(r&1){ if(exc[1]) EmptyExcept(); else {c=2;ntSet(80,&c,sizeof c);} }                 // working sets
  if(r&128) FlushVolumes();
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
  pfT=pfU=0; EnumPageFilesW(PageFile,0);
  struct { SIZE_T cur,peak; ULONG f; SIZE_T a,b,c,d; ULONG e,g; } fc={0};
  if(ntQuery&&ntQuery(21,&fc,sizeof fc,0)>=0){ cacheU=fc.cur/GB; cacheT=fc.peak/GB; }
  if(on&&cfg[2]&&(m.dwMemoryLoad>=cfg[1]||(pfT>0&&pfU/pfT*100>=cfg[3])||(cacheT>0&&cacheU/cacheT*100>=cfg[4]))&&GetTickCount64()-lastPurge>60000) Purge();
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
// EcoQoS (Modo de Eficiência). Só mexe em quem está no padrão do Windows.
bool Eco(HANDLE h,bool enable){
  PROCESS_POWER_THROTTLING_STATE st={1};
  if(enable&&GetProcessInformation(h,ProcessPowerThrottling,&st,sizeof st)&&(st.ControlMask&1))return false;
  st.Version=1; st.ControlMask=st.StateMask=enable?1:0;
  return SetProcessInformation(h,ProcessPowerThrottling,&st,sizeof st)!=0;
}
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
  if(game&&(flags&1024)) IoPrio(h,2,3,&s.io);
  if(!game&&(flags&8192)) s.eco=Eco(h,true);
  saved.push_back(s); CloseHandle(h);
}

const wchar_t* Base(const wchar_t*p){ const wchar_t*b=wcsrchr(p,L'\\'); return b?b+1:p; }
// Nunca baixar prioridade, aplicar eficiência ou fechar: Steam, anti-cheats e Windows.
bool Protected(const std::wstring&n){
  if(wcsstr(exc,n.c_str()))return true;
  return wcsstr(L";steam.exe;steamwebhelper.exe;steamservice.exe;vgc.exe;vgtray.exe;easyanticheat.exe;easyanticheat_eos.exe;beservice.exe;"
    L"faceit.exe;faceitclient.exe;faceitservice.exe;eaanticheat.gameservice.exe;eaanticheat.gameservicelauncher.exe;pnkbstra.exe;pnkbstrb.exe;gamemon.des;gameguard.des;"
    L"system;csrss.exe;dwm.exe;explorer.exe;winlogon.exe;svchost.exe;audiodg.exe;lsass.exe;services.exe;smss.exe;wininit.exe;taskmgr.exe;conhost.exe;fontdrvhost.exe;fidelisoptimizer.exe;",n.c_str())!=0;
}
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
    if(!background||Protected(n))continue;
    std::wstring k=prof[cur].kill; CharLowerW(&k[0]);
    bool close=((flags&128)&&k.find(n)!=std::wstring::npos) ||
      ((flags&64)&&wcsstr(L";gamebar.exe;gamebarftserver.exe;",n.c_str()));
    if(close){
      HANDLE h=OpenProcess(PROCESS_TERMINATE,FALSE,e.th32ProcessID);
      if(h){TerminateProcess(h,0);CloseHandle(h);}
    } else {
      bool low=false,eco=false;
      for(int a=0;a<9;a++) if(!wcscmp(e.szExeFile,APPS[a])){ low=(cfg[6]>>a)&1; eco=(cfg[7]>>a)&1; }
      if(wcsstr(lowX,n.c_str())) low=true;
      if(wcsstr(ecoX,n.c_str())) eco=true;
      DWORD keep=flags; if(!low) flags&=~2u; if(!eco) flags&=~8192u;
      if(flags&(2|8192)) Touch(e.th32ProcessID,BELOW_NORMAL_PRIORITY_CLASS,false);
      flags=keep;
    }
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
    int i=0;
    for(auto name:{L"SysMain",L"WSearch",L"wuauserv",L"BITS",L"DoSvc"}){
      if(!((cfg[8]>>i++)&1))continue;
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
  if(flags&256) PlanOn();
  if(flags&2048) ParkOn();
  if(flags&4096) GpuOn();
  if(flags&32768) Change(HKEY_CURRENT_USER,PUSH,L"ToastEnabled",L"bakToast",0);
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
    if(s.io) IoPrio(h,3,2,0);
    if(s.eco) Eco(h,false);
    CloseHandle(h);
  }
  saved.clear(); Services(false); ParkBack(); GpuBack(); PlanBack(); ToastBack(); cur=-1;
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
bool shaderRun=false;
DWORD WINAPI Clean(LPVOID w){
  const wchar_t* dirs[]={L"%TEMP%",L"%SystemRoot%\\Prefetch",L"%LOCALAPPDATA%\\D3DSCache",L"%LOCALAPPDATA%\\NVIDIA\\DXCache",
    L"%LOCALAPPDATA%\\NVIDIA\\GLCache",L"%LOCALAPPDATA%\\AMD\\DxCache",L"%LOCALAPPDATA%\\AMD\\DxcCache"};
  ULONGLONG total=0; wchar_t p[MAX_PATH];
  for(int i=0;i<7;i++){ if((i>=2)!=shaderRun||(i<2&&!((cfg[10]>>i)&1)))continue; auto d=dirs[i]; DWORD n=ExpandEnvironmentStringsW(d,p,MAX_PATH); if(n&&n<=MAX_PATH&&!wcschr(p,L'%')){
    std::wstring s=p; while(!s.empty()&&s.back()==L'\\')s.pop_back(); total+=Wipe(s); } }
  wsprintfW(p,L"%u MB liberados.",(unsigned)(total>>20));
  MessageBoxW((HWND)w,p,L"FidelisOptimizer",MB_ICONINFORMATION); return 0;
}

void Toast(HWND w,const wchar_t*t);
const wchar_t* HEAVY=L";chrome.exe;msedge.exe;firefox.exe;opera.exe;brave.exe;discord.exe;spotify.exe;";
std::wstring ExeOf(DWORD pid){
  wchar_t p[MAX_PATH]=L""; DWORD n=MAX_PATH; HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
  if(h){ QueryFullProcessImageNameW(h,0,p,&n); CloseHandle(h); }
  return Base(p);
}
BOOL CALLBACK AskClose(HWND h,LPARAM){
  if(!IsWindowVisible(h))return TRUE; DWORD pid=0; GetWindowThreadProcessId(h,&pid);
  std::wstring n=L";"+ExeOf(pid)+L";"; CharLowerW(&n[0]);
  for(int a=0;a<9;a++) if(((cfg[9]>>a)&1)&&n==L";"+std::wstring(APPS[a])+L";"&&!Protected(n)) PostMessageW(h,WM_CLOSE,0,0);
  return TRUE;
}
void Vram(HWND w){
  PDH_HQUERY q; PDH_HCOUNTER c; if(PdhOpenQueryW(0,0,&q))return;
  PdhAddEnglishCounterW(q,L"\\GPU Process Memory(*)\\Dedicated Usage",0,&c); PdhCollectQueryData(q);
  DWORD size=0,n=0; wchar_t line[200];
  swprintf_s(line,L"VRAM livre: %.1f de %.1f GB\n\nQuem mais usa:\n",vramT>vramU?vramT-vramU:0,vramT); std::wstring m=line;
  if(PdhGetFormattedCounterArrayW(c,PDH_FMT_LARGE,&size,&n,0)==PDH_MORE_DATA){
    std::vector<BYTE> b(size); auto it=(PDH_FMT_COUNTERVALUE_ITEM_W*)b.data();
    if(!PdhGetFormattedCounterArrayW(c,PDH_FMT_LARGE,&size,&n,it)) for(int k=0;k<5;k++){
      int top=-1; for(DWORD i=0;i<n;i++) if(it[i].szName&&(top<0||it[i].FmtValue.largeValue>it[top].FmtValue.largeValue)) top=i;
      if(top<0||it[top].FmtValue.largeValue<(50<<20))break;
      DWORD pid=0; swscanf_s(it[top].szName,L"pid_%u",&pid);
      swprintf_s(line,L"• %.100s: %lld MB\n",ExeOf(pid).c_str(),it[top].FmtValue.largeValue>>20); m+=line;
      it[top].szName=0;
    }
  }
  PdhCloseQuery(q);
  if(active){ MessageBoxW(w,m.c_str(),L"VRAM (só diagnóstico durante o jogo)",MB_OK); return; }
  m+=L"\nPedir para os apps marcados na setinha fecharem? Salve o que estiver fazendo antes.";
  if(MessageBoxW(w,m.c_str(),L"VRAM",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES){ EnumWindows(AskClose,0); Toast(w,L"✓ Pedido de fechamento enviado"); }
}
void Settings(bool save){
  const wchar_t* key=L"Software\\FidelisOptmizer";
  if(save){
    RegSetKeyValueW(HKEY_CURRENT_USER,key,L"cfg2",REG_BINARY,cfg,sizeof cfg);
    RegSetKeyValueW(HKEY_CURRENT_USER,key,L"profiles",REG_BINARY,prof.data(),DWORD(prof.size()*sizeof(Profile)));
    return;
  }
  DWORD n=sizeof cfg; RegGetValueW(HKEY_CURRENT_USER,key,L"cfg2",RRF_RT_REG_BINARY,0,cfg,&n);
  n=0; if(!RegGetValueW(HKEY_CURRENT_USER,key,L"profiles",RRF_RT_REG_BINARY,0,0,&n)&&n){
    prof.resize(n/sizeof(Profile)); RegGetValueW(HKEY_CURRENT_USER,key,L"profiles",RRF_RT_REG_BINARY,0,prof.data(),&n); }
  n=sizeof lowX; RegGetValueW(HKEY_CURRENT_USER,key,L"lowX",RRF_RT_REG_SZ,0,lowX,&n);
  n=sizeof ecoX; RegGetValueW(HKEY_CURRENT_USER,key,L"ecoX",RRF_RT_REG_SZ,0,ecoX,&n);
  n=sizeof exc; RegGetValueW(HKEY_CURRENT_USER,key,L"exc",RRF_RT_REG_SZ,0,exc,&n);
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
  Text(g,t,18,y,300,23,13,WHITE); Box(g,324,y+2,42,20,10,v?ACC:LINE);
  SolidBrush k(WHITE); g.FillEllipse(&k,v?349.f:327.f,y+5,14.f,14.f); hits.push_back({RectF(18,y,348,23),id});
}
void Paint(HWND w){
  PAINTSTRUCT ps; HDC dc=BeginPaint(w,&ps); RECT r; GetClientRect(w,&r);
  HDC m=CreateCompatibleDC(dc); HBITMAP bm=CreateCompatibleBitmap(dc,r.right,r.bottom); HGDIOBJ old=SelectObject(m,bm);
  {
    Graphics g(m); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.Clear(BG); g.ScaleTransform(S,S); hits.clear(); wchar_t t[300];
    Text(g,L"FidelisOptimizer",62,10,240,40,20,WHITE);
    Box(g,324,20,42,20,10,on?ACC:LINE); { SolidBrush k(WHITE); g.FillEllipse(&k,on?349.f:327.f,23.f,14.f,14.f); } hits.push_back({RectF(318,14,54,32),1});
    const wchar_t* tabs[3]={L"Memória",L"Jogos",L"Sistema"};
    for(int i=0;i<3;i++){ Btn(g,2+i,18.f+i*118,58,112,30,tabs[i]); if(tab==i) Box(g,48.f+i*118,84,52,3,1,WHITE); }
    if(tab==0){
      const wchar_t* title[3]={L"Física",L"Arquivo de paginação",L"Cache do sistema"};
      const wchar_t* row[3]={L"Utilizada",L"Livre",L"Total disponível"};
      double val[3]={ramU,pfU,cacheU}, mx[3]={ramT,pfT,cacheT}; DWORD lim[3]={cfg[1],cfg[3],cfg[4]};
      for(int i=0;i<3;i++){
        float y=92.f+i*73; double pc=mx[i]>0?val[i]/mx[i]*100:0; double v[2]={val[i],mx[i]-val[i]};
        Box(g,10,y,364,19,4,CARD); Text(g,title[i],16,y,300,19,12,WHITE);
        for(int k=0;k<3;k++){
          double x=k<2?v[k]:mx[i]; if(x<0)x=0;
          if(k==0) swprintf_s(t,L"%.3f%%",pc);
          else if(x<1) swprintf_s(t,L"%.0f MB",x*1024);
          else swprintf_s(t,L"%.1f GB",x);
          Color c=pc>=lim[i]?Color(232,120,60):WHITE;
          Text(g,row[k],60,y+20+k*17,130,17,12,pc>=lim[i]?c:DIM); Text(g,t,200,y+20+k*17,150,17,12,c);
        }
      }
      swprintf_s(t,L"Em espera: %.1f GB   •   VRAM: %.1f / %.1f GB",standby,vramU,vramT);
      Text(g,t,0,312,384,18,11,DIM,true);
      Tog(g,20,334,L"Limpar automaticamente",cfg[2]!=0);
      const wchar_t* n[3]={L"RAM",L"paginação",L"cache"}; int ix[3]={1,3,4};
      for(int i=0;i<3;i++){ float y=364.f+i*31;
        swprintf_s(t,L"Limite de %s: %u%%",n[i],cfg[ix[i]]); Text(g,t,18,y,240,26,13,WHITE);
        Btn(g,i?22+i*2:21,270,y,44,26,L"−"); Btn(g,i?23+i*2:22,322,y,44,26,L"+"); }
      Btn(g,23,18,476,306,40,L"Limpar memória"); Btn(g,54,328,476,38,40,L"▼");
    } else if(tab==1){
      Box(g,10,90,364,96,10,CARD); if(!prof.empty()) Box(g,10,226,364,sub2==2?232.f:sub2==0?162.f:132.f,10,CARD);
      bool has=!prof.empty(); if(sel>=(int)prof.size())sel=0;
      Text(g,active?L"Jogo aberto: perfil aplicado":L"Aguardando o jogo",18,92,348,22,12,DIM,true);
      Btn(g,30,18,116,36,30,L"‹"); Btn(g,31,330,116,36,30,L"›");
      Text(g,has?Base(prof[sel].path):L"Nenhum jogo adicionado",58,116,268,30,14,WHITE,true);
      Btn(g,32,18,150,170,30,L"Adicionar jogo (.exe)"); Btn(g,33,196,150,170,30,L"Remover jogo");
      if(has){
        const wchar_t* sec[3]={L"Desempenho",L"Energia",L"Segundo plano"};
        for(int i=0;i<3;i++){ Btn(g,70+i,18.f+i*118,192,112,28,sec[i]); if(sub2==i) Box(g,48.f+i*118,216,52,3,1,WHITE); }
        const wchar_t* a[16]={L"Limpar RAM ao abrir",L"Prioridade: jogo alta, fundo baixa",L"Núcleos físicos, sem o 0 (teste)",
          L"Pausar serviços e Windows Update",L"Timer de 0,5 ms",L"Limpar DNS",L"Fechar Xbox Game Bar",L"Fechar programas ao abrir o jogo",
          L"Plano de desempenho máximo",L"Sem otimização de tela cheia (teste)",L"Prioridade de disco (E/S) alta",
          L"Desativar Core Parking",L"GPU NVIDIA em energia máxima",L"Modo de eficiência nos apps de fundo",L"Usar a placa de vídeo dedicada",L"Silenciar notificações (teste)"};
        const int list[3][7]={{1,2,10,9,14,-1,-1},{8,11,12,4,-1,-1,-1},{0,3,5,6,7,13,15}};
        for(int i=0;i<7;i++){ int b=list[sub2][i]; if(b<0)continue; float y=232.f+i*(sub2==2?23:30);
          Tog(g,100+b,y,a[b],(prof[sel].flags>>b)&1);
          int arrow=b==1?200:b==13?201:b==3?202:0; if(arrow) Btn(g,arrow,292,y+1,26,21,L"▼"); }
        if(sub2==2){
          swprintf_s(t,L"Serão fechados: %s",prof[sel].kill[1]?prof[sel].kill+1:L"nenhum programa escolhido");
          Text(g,t,18,394,348,20,12,DIM);
          Btn(g,34,18,420,230,30,L"Escolher programas a fechar"); Btn(g,35,252,420,114,30,L"Limpar lista");
        }
      }
      Btn(g,53,18,498,306,36,L"Verificar e liberar VRAM"); Btn(g,203,328,498,38,36,L"▼");
    } else {
      DWORD nv=Read(HKEY_CURRENT_USER,APP,L"nv",0);
      Box(g,10,92,364,124,10,CARD); Box(g,10,222,364,68,10,CARD); Box(g,10,296,364,100,10,CARD);
      Text(g,L"WINDOWS",18,96,348,18,12,DIM);
      Tog(g,51,116,L"Modo de Jogo",Read(HKEY_CURRENT_USER,GM,L"AutoGameModeEnabled",1)!=0);
      Tog(g,52,140,L"HAGS (exige reiniciar o PC)",Read(HKEY_LOCAL_MACHINE,GPU,L"HwSchMode",1)==2);
      Btn(g,36,18,166,138,28,L"Limpar temporários"); Btn(g,204,158,166,30,28,L"▼"); Btn(g,55,196,166,170,28,L"⚠ Cache de shaders");
      Text(g,L"Shaders: só se houver problema de driver após atualização",18,196,348,18,11,Color(232,120,60),true);
      Text(g,L"CACHE DE SHADERS NVIDIA",18,226,348,18,12,DIM);
      const wchar_t* opt[3]={L"Padrão",L"10 GB",L"Ilimitado"}; DWORD val[3]={0,10240,0xFFFFFFFF};
      for(int i=0;i<3;i++){ Btn(g,90+i,18.f+i*118,250,112,30,opt[i]); if(nv==val[i]) Box(g,48.f+i*118,276,52,3,1,WHITE); }
      Text(g,L"PROGRAMA",18,300,348,18,12,DIM);
      Tog(g,59,346,L"Fechar (X) manda para a bandeja",cfg[5]!=0);
      Text(g,L"✓ Executando como Administrador",18,372,348,20,12,DIM);
    }
    Btn(g,37,18,544,348,36,L"Reverter todas as alterações");
    Text(g,note,0,584,384,22,12,WHITE,true);
  }
  HICON ic=(HICON)LoadImageW(GetModuleHandleW(0),MAKEINTRESOURCEW(1),IMAGE_ICON,int(36*S),int(36*S),LR_SHARED);
  DrawIconEx(m,int(18*S),int(12*S),ic,int(36*S),int(36*S),0,0,DI_NORMAL);
  BitBlt(dc,0,0,r.right,r.bottom,m,0,0,SRCCOPY);
  SelectObject(m,old); DeleteObject(bm); DeleteDC(m); EndPaint(w,&ps);
}
void Clear(HWND w){ Toast(w,L"Limpando..."); wchar_t t[80]; DWORD keep=cfg[0]; cfg[0]|=2; int mb=Purge(); cfg[0]=keep; swprintf_s(t,L"✓ %d MB liberados",mb); Monitor(); Toast(w,t); }

void Apps(HWND w){
  const wchar_t* app[][2]={{L"Google Chrome",L"chrome.exe"},{L"Microsoft Edge",L"msedge.exe"},{L"Firefox",L"firefox.exe"},
    {L"Opera / Opera GX",L"opera.exe"},{L"Brave",L"brave.exe"},{L"Discord (encerra a voz)",L"discord.exe"},{L"Spotify",L"spotify.exe"},
    {L"Microsoft Teams",L"ms-teams.exe"},{L"OneDrive (pausa a sincronização)",L"onedrive.exe"},
    {L"Epic Games Launcher (não use em jogos da Epic)",L"epicgameslauncher.exe"},{L"Adobe Creative Cloud",L"creative cloud.exe"},
    {L"Wallpaper Engine",L"wallpaper64.exe"}};
  std::wstring list=prof[sel].kill; CharLowerW(&list[0]);
  HMENU menu=CreatePopupMenu(); int n=ARRAYSIZE(app);
  for(int i=0;i<n;i++) AppendMenuW(menu,list.find(L";"+std::wstring(app[i][1])+L";")!=std::wstring::npos?MF_CHECKED:0,i+1,app[i][0]);
  std::vector<std::wstring> mine;
  for(size_t a=1,b;(b=list.find(L';',a))!=std::wstring::npos;a=b+1){
    std::wstring x=list.substr(a,b-a); bool preset=false;
    for(int i=0;i<n;i++) preset|=x==app[i][1];
    if(!preset) mine.push_back(x);
  }
  if(!mine.empty()){ AppendMenuW(menu,MF_SEPARATOR,0,0); AppendMenuW(menu,MF_GRAYED,0,L"Adicionados por você (clique para remover)"); }
  for(int i=0;i<(int)mine.size();i++) AppendMenuW(menu,MF_CHECKED,200+i,mine[i].c_str());
  AppendMenuW(menu,MF_SEPARATOR,0,0); AppendMenuW(menu,0,100,L"+ Adicionar meu programa (.exe)...");
  POINT p; GetCursorPos(&p);
  int c=TrackPopupMenu(menu,TPM_RETURNCMD,p.x,p.y,0,w,0); DestroyMenu(menu);
  if(!c)return;
  std::wstring name;
  if(c==100){ wchar_t f[260]=L""; if(!Pick(w,f))return; name=Base(f); CharLowerW(&name[0]); }
  else if(c>=200) name=mine[c-200];
  else name=app[c-1][1];
  std::wstring key=L";"+name+L";";
  if(Protected(key)){
    Toast(w,L"Processo protegido: não pode ser fechado"); return; }
  size_t at=list.find(key);
  if(at!=std::wstring::npos){ std::wstring k=prof[sel].kill; k.erase(at,name.size()+1); wcscpy_s(prof[sel].kill,k.c_str()); Toast(w,L"✓ Removido da lista"); }
  else if(list.size()+name.size()<254){ wcscat_s(prof[sel].kill,(name+L";").c_str()); Toast(w,L"✓ Será fechado ao abrir o jogo"); }
}

const wchar_t* Warn(int id){
  switch(id){
    case 10: return L"Limpar a memória dos processos pode causar engasgos, principalmente durante a partida.";
    case 12: return L"Gravar a lista modificada usa o disco e pode causar travadinhas.";
    case 17: return L"Gravar o cache de arquivos usa o disco e pode causar travadinhas.";
    case 13: return L"Limpar toda a Standby List faz o jogo reler arquivos do disco e pode causar engasgos.";
    case 20: return L"A limpeza automática pode acontecer no meio da partida e causar engasgos.";
    case 91: case 92: return L"Um cache maior ocupa mais espaço no disco. Esta opção altera o driver NVIDIA.";
    case 51: return L"Ligar o Modo de Jogo pode afetar gravações e programas em segundo plano em alguns PCs.";
    case 52: return L"O HAGS pode causar instabilidade ou queda de FPS em alguns PCs. Exige reiniciar.";
    case 101: return L"Alguns anti-cheats podem bloquear a mudança de prioridade. A voz e outros programas podem falhar.";
    case 102: return L"*NÃO RECOMENDADO* (fase de testes)\nLimitar os núcleos pode diminuir o FPS em alguns casos.";
    case 103: return L"A busca do Windows, atualizações e downloads do sistema param durante o jogo.";
    case 106: return L"Fechar a Xbox Game Bar pode perder uma gravação em andamento.";
    case 107: return L"Os programas da lista são fechados à força. Trabalho não salvo será perdido.";
    case 108: return L"Aumenta consumo e temperatura. Em notebook, reduz a duração da bateria.";
    case 109: return L"Alternar entre janelas (Alt+Tab) pode ficar mais lento ou o jogo pode piorar.";
    case 111: return L"Aumenta consumo e temperatura.\nEm Ryzen X3D com dois CCDs, pode REDUZIR o FPS.";
    case 113: return L"Os apps de fundo ficam mais lentos. A voz do Discord pode falhar.";
    case 112: return L"A placa de vídeo consome e esquenta mais. Não use em notebook na bateria.";
  }
  return 0;
}
bool IsOn(int id){
  if(id>=10&&id<18) return (cfg[0]>>(id-10))&1;
  if(id==20) return cfg[2]!=0;
  if(id==91||id==92) return Read(HKEY_CURRENT_USER,APP,L"nv",0)==(id==91?10240:0xFFFFFFFF);
  if(id==51) return Read(HKEY_CURRENT_USER,GM,L"AutoGameModeEnabled",1)!=0;
  if(id==52) return Read(HKEY_LOCAL_MACHINE,GPU,L"HwSchMode",1)==2;
  return id>=100&&!prof.empty()&&((prof[sel].flags>>(id-100))&1);
}

void Click(HWND w,int id);
void Exceptions(HWND w){
  std::vector<std::wstring> it={L"discord.exe",L"obs64.exe",L"spotify.exe",L"chrome.exe",L"msedge.exe"};
  std::wstring list=exc;
  for(size_t a=1,b;(b=list.find(L';',a))!=std::wstring::npos;a=b+1){ std::wstring n=list.substr(a,b-a);
    bool has=false; for(auto&x:it) has|=x==n; if(!has)it.push_back(n); }
  HMENU m=CreatePopupMenu(); AppendMenuW(m,MF_GRAYED,0,L"Steam, anti-cheats e Windows: sempre protegidos");
  for(int i=0;i<(int)it.size();i++) AppendMenuW(m,list.find(L";"+it[i]+L";")!=std::wstring::npos?MF_CHECKED:0,i+1,it[i].c_str());
  AppendMenuW(m,MF_SEPARATOR,0,0); AppendMenuW(m,0,100,L"Adicionar programa (.exe)...");
  POINT p; GetCursorPos(&p); int c=TrackPopupMenu(m,TPM_RETURNCMD,p.x,p.y,0,w,0); DestroyMenu(m);
  if(!c)return;
  std::wstring name;
  if(c==100){ wchar_t f[260]=L""; if(!Pick(w,f))return; name=Base(f); CharLowerW(&name[0]); } else name=it[c-1];
  size_t at=list.find(L";"+name+L";");
  if(at!=std::wstring::npos){ if(c==100)return; list.erase(at,name.size()+1); } else list+=name+L";";
  if(list.size()>1023)return;
  Restore(); wcscpy_s(exc,list.c_str());
  RegSetKeyValueW(HKEY_CURRENT_USER,L"Software\\FidelisOptmizer",L"exc",REG_SZ,exc,DWORD(list.size()+1)*2);
  Toast(w,L"✓ Exceções atualizadas");
}
bool Task(const std::wstring&args){
  std::wstring c=L"schtasks.exe "+args; STARTUPINFOW si={sizeof si}; PROCESS_INFORMATION pi;
  if(!CreateProcessW(0,&c[0],0,0,FALSE,CREATE_NO_WINDOW,0,0,&si,&pi))return false;
  WaitForSingleObject(pi.hProcess,10000); DWORD r=1; GetExitCodeProcess(pi.hProcess,&r);
  CloseHandle(pi.hProcess); CloseHandle(pi.hThread); return r==0;
}
void Tray(HWND w,DWORD op){
  NOTIFYICONDATAW n={sizeof n}; n.hWnd=w; n.uID=1; n.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP; n.uCallbackMessage=WM_APP;
  n.hIcon=LoadIconW(GetModuleHandleW(0),MAKEINTRESOURCEW(1)); wcscpy_s(n.szTip,L"FidelisOptimizer"); Shell_NotifyIconW(op,&n);
}
void Choose(HWND w,const wchar_t*const*names,int n,DWORD&mask){
  HMENU m=CreatePopupMenu(); AppendMenuW(m,MF_GRAYED,0,L"Desmarcado = não mexer");
  for(int i=0;i<n;i++) AppendMenuW(m,(mask>>i)&1?MF_CHECKED:0,i+1,names[i]);
  POINT p; GetCursorPos(&p); int c=TrackPopupMenu(m,TPM_RETURNCMD,p.x,p.y,0,w,0); DestroyMenu(m);
  if(c){ Restore(); mask^=1u<<(c-1); }
}
// Lista de apps de uma opção: os prontos (desmarcado = exceção) e os adicionados pelo usuário.
void AppList(HWND w,const wchar_t*title,DWORD&mask,wchar_t*extra,const wchar_t*key){
  std::vector<std::wstring> it; std::wstring list=extra;
  for(size_t a=1,b;(b=list.find(L';',a))!=std::wstring::npos;a=b+1) it.push_back(list.substr(a,b-a));
  HMENU m=CreatePopupMenu(); AppendMenuW(m,MF_GRAYED,0,title);
  for(int i=0;i<9;i++) AppendMenuW(m,(mask>>i)&1?MF_CHECKED:0,i+1,APPS[i]);
  if(!it.empty()){ AppendMenuW(m,MF_SEPARATOR,0,0); AppendMenuW(m,MF_GRAYED,0,L"Adicionados por você (clique para remover)"); }
  for(int i=0;i<(int)it.size();i++) AppendMenuW(m,MF_CHECKED,20+i,it[i].c_str());
  AppendMenuW(m,MF_SEPARATOR,0,0); AppendMenuW(m,0,100,L"+ Adicionar meu programa (.exe)...");
  POINT p; GetCursorPos(&p); int c=TrackPopupMenu(m,TPM_RETURNCMD,p.x,p.y,0,w,0); DestroyMenu(m);
  if(!c)return;
  if(c==100){
    wchar_t f[260]=L""; if(!Pick(w,f))return; std::wstring name=Base(f); CharLowerW(&name[0]);
    std::wstring k=L";"+name+L";";
    if(Protected(k)){ Toast(w,L"Esse programa é protegido ou está nas exceções"); return; }
    for(int i=0;i<9;i++) if(name==APPS[i]){ Restore(); mask|=1u<<i; Toast(w,L"✓ Marcado na lista"); return; }
    if(list.find(k)!=std::wstring::npos||list.size()+name.size()>1020)return;
    list+=name+L";"; Toast(w,L"✓ Programa adicionado");
  } else if(c>=20) list.erase(list.find(L";"+it[c-20]+L";"),it[c-20].size()+1);
  else mask^=1u<<(c-1);
  Restore(); wcscpy_s(extra,1024,list.c_str());
  RegSetKeyValueW(HKEY_CURRENT_USER,L"Software\\FidelisOptmizer",key,REG_SZ,extra,DWORD(list.size()+1)*2);
}
void Areas(HWND w){
  const wchar_t* a[8]={L"Working set*",L"Cache de arquivos do sistema",L"Lista de páginas modificadas*",L"Standby list*",
    L"Standby list (sem prioridade)",L"Cache do registro",L"Combinar listas de memória",L"Cache de arquivos modificados"};
  HMENU m=CreatePopupMenu(); for(int i=0;i<8;i++) AppendMenuW(m,(cfg[0]>>i)&1?MF_CHECKED:0,i+1,a[i]);
  AppendMenuW(m,MF_SEPARATOR,0,0); AppendMenuW(m,0,100,L"Exceções de processos..."); AppendMenuW(m,MF_GRAYED,0,L"* pode causar travadinhas");
  POINT p; GetCursorPos(&p);
  int c=TrackPopupMenu(m,TPM_RETURNCMD,p.x,p.y,0,w,0); DestroyMenu(m);
  if(c==100) Exceptions(w); else if(c) Click(w,9+c);
}
void Click(HWND w,int id){
  const wchar_t* warn=Warn(id);
  if(warn&&!IsOn(id)){
    std::wstring m=std::wstring(warn)+L"\n\nDeseja ativar?";
    if(MessageBoxW(w,m.c_str(),L"Atenção",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return;
  }
  int n=(int)prof.size();
  if(id==1){ on=!on; if(!on)Restore(); }
  else if(id>=2&&id<=4) tab=id-2;
  else if(id==24&&cfg[3]>40) cfg[3]-=5;
  else if(id==25&&cfg[3]<95) cfg[3]+=5;
  else if(id==26&&cfg[4]>40) cfg[4]-=5;
  else if(id==27&&cfg[4]<95) cfg[4]+=5;
  else if(id==51) Change(HKEY_CURRENT_USER,GM,L"AutoGameModeEnabled",L"bakGM",!Read(HKEY_CURRENT_USER,GM,L"AutoGameModeEnabled",1));
  else if(id==52){ Change(HKEY_LOCAL_MACHINE,GPU,L"HwSchMode",L"bakHAGS",Read(HKEY_LOCAL_MACHINE,GPU,L"HwSchMode",1)==2?1:2); Toast(w,L"Reinicie o PC para aplicar"); }
  else if(id>=90&&id<93){ DWORD v=id==90?0:id==91?10240:0xFFFFFFFF;
    if(NvCache(v)){ RegSetKeyValueW(HKEY_CURRENT_USER,APP,L"nv",REG_DWORD,&v,4); Toast(w,L"✓ Cache NVIDIA atualizado"); }
    else Toast(w,L"Driver NVIDIA não aceitou a alteração"); }
  else if(id==57) Exceptions(w);
  else if(id==59) cfg[5]=!cfg[5];
  else if(id>=10&&id<18) cfg[0]^=1u<<(id-10);
  else if(id==20) cfg[2]=!cfg[2];
  else if(id==21&&cfg[1]>40) cfg[1]-=5;
  else if(id==22&&cfg[1]<95) cfg[1]+=5;
  else if(id==23) Clear(w);
  else if(id==54) Areas(w);
  else if(id==200) AppList(w,L"Ficam com prioridade baixa (desmarque para exceção)",cfg[6],lowX,L"lowX");
  else if(id==201) AppList(w,L"Entram no modo de eficiência (desmarque para exceção)",cfg[7],ecoX,L"ecoX");
  else if(id==202){ const wchar_t* sv[5]={L"SysMain (Superfetch)",L"Windows Search",L"Windows Update",L"Transferência em segundo plano (BITS)",L"Otimização de Entrega"}; Choose(w,sv,5,cfg[8]); }
  else if(id==203) Choose(w,APPS,9,cfg[9]);
  else if(id==204){ const wchar_t* tp[2]={L"Arquivos temporários",L"Prefetch"}; Choose(w,tp,2,cfg[10]); }
  else if(id==53) Vram(w);
  else if(id==30&&n) sel=(sel+n-1)%n;
  else if(id==31&&n) sel=(sel+1)%n;
  else if(id==32){ Profile p={L"",L";",0xFB}; if(Pick(w,p.path)){ Restore(); prof.push_back(p); sel=n; Toast(w,L"✓ Perfil criado");
      MessageBoxW(w,L"Já vêm ligadas: limpar RAM, prioridades, pausar serviços, timer, DNS, fechar Game Bar e fechar a lista (vazia).\n\nServiços param durante o jogo e gravações da Game Bar podem ser perdidas. Revise o perfil antes de jogar.",L"Atenção",MB_ICONWARNING); } }
  else if(id==33&&n&&MessageBoxW(w,L"Remover este jogo? As configurações do perfil serão perdidas.",L"Remover jogo",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES){ Restore(); if(prof[sel].flags&512) Fso(prof[sel],w,false); if(prof[sel].flags&16384) Dgpu(prof[sel],w,false); prof.erase(prof.begin()+sel); sel=0; Toast(w,L"✓ Jogo removido"); }
  else if(id==34&&n){ Restore(); Apps(w); }
  else if(id==35&&n){ wcscpy_s(prof[sel].kill,L";"); Toast(w,L"✓ Lista esvaziada"); }
  else if(id==36){ if(MessageBoxW(w,L"Apagar arquivos temporários e o Prefetch?\nFeche instaladores e documentos abertos antes.",L"Atenção",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES){
      shaderRun=false; CloseHandle(CreateThread(0,0,Clean,w,0,0)); Toast(w,L"Limpando arquivos..."); } }
  else if(id==55){
    if(MessageBoxW(w,L"*NÃO RECOMENDADO*\n\nSó use se tiver problemas de driver após uma atualização.\nPode causar engasgos e queda de FPS até os shaders serem recriados.\n\nContinuar?",L"Cache de shaders (1 de 2)",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES &&
       MessageBoxW(w,L"Tem certeza? Feche todos os jogos. O cache apagado não pode ser recuperado.",L"Cache de shaders (2 de 2)",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES){
      shaderRun=true; CloseHandle(CreateThread(0,0,Clean,w,0,0)); Toast(w,L"Limpando shaders..."); } }
  else if(id==37&&MessageBoxW(w,L"Reverter todas as alterações e desligar a otimização?",L"Reverter",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES){ on=false; Restore(); Services(false); ParkBack(); GpuBack(); PlanBack(); ToastBack(); for(auto&p:prof){ if(p.flags&512) Fso(p,w,false); if(p.flags&16384) Dgpu(p,w,false); }
    Undo(HKEY_CURRENT_USER,GM,L"AutoGameModeEnabled",L"bakGM"); Undo(HKEY_LOCAL_MACHINE,GPU,L"HwSchMode",L"bakHAGS");
    if(Read(HKEY_CURRENT_USER,APP,L"nv",0)&&NvCache(0)) RegDeleteKeyValueW(HKEY_CURRENT_USER,APP,L"nv");
    Toast(w,L"✓ Alterações revertidas. Otimização desligada."); }
  else if(id>=70&&id<73) sub2=id-70;
  else if(id==80||id==81) sub1=id-80;
  else if(id>=100&&id<116&&n){ Restore();
    if(id==114) Dgpu(prof[sel],w,!(prof[sel].flags&16384));
    else if(id==109) Fso(prof[sel],w,!(prof[sel].flags&512));
    else prof[sel].flags^=1u<<(id-100); }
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
  case WM_PAINT: Paint(w); return 0;
  case WM_CLOSE: if(cfg[5]){ Tray(w,NIM_ADD); ShowWindow(w,SW_HIDE); return 0; } break;
  case WM_APP:
    if(lp==WM_LBUTTONUP){ Tray(w,NIM_DELETE); ShowWindow(w,SW_SHOW); SetForegroundWindow(w); }
    else if(lp==WM_RBUTTONUP){ HMENU m=CreatePopupMenu(); AppendMenuW(m,0,1,L"Abrir"); AppendMenuW(m,0,2,L"Sair");
      POINT p; GetCursorPos(&p); SetForegroundWindow(w); int c=TrackPopupMenu(m,TPM_RETURNCMD,p.x,p.y,0,w,0); DestroyMenu(m);
      if(c==1){ Tray(w,NIM_DELETE); ShowWindow(w,SW_SHOW); } if(c==2) DestroyWindow(w); }
    return 0;
  case WM_ERASEBKGND: return 1;
  case WM_ENDSESSION: if(wp)Restore(); return 0;
  case WM_DESTROY: Tray(w,NIM_DELETE); Restore(); PostQuitMessage(0); return 0;
  }
  return DefWindowProcW(w,msg,wp,lp);
}

int WINAPI wWinMain(HINSTANCE hi,HINSTANCE,PWSTR,int show){
  CreateMutexW(0,TRUE,L"FidelisOptimizer"); if(GetLastError()==ERROR_ALREADY_EXISTS){ HWND o=FindWindowW(L"FidelisOpt",0); if(o){ ShowWindow(o,SW_SHOW); SetForegroundWindow(o); } return 0; }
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
  HWND w=CreateWindowW(c.lpszClassName,L"FidelisOptimizer",st,CW_USEDEFAULT,0,r.right-r.left,r.bottom-r.top,0,0,hi,0);
  BOOL dark=TRUE; DwmSetWindowAttribute(w,20,&dark,sizeof dark);
  Services(false); ParkBack(); GpuBack(); PlanBack(); ToastBack();
  if(Read(HKEY_CURRENT_USER,APP,L"auto",0)&&Task(L"/delete /f /tn FidelisOptimizer")) RegDeleteKeyValueW(HKEY_CURRENT_USER,APP,L"auto");
  SetTimer(w,1,2000,0); Monitor(); ShowWindow(w,show);
  MSG m; while(GetMessageW(&m,0,0,0)>0){ TranslateMessage(&m); DispatchMessageW(&m); }
  GdiplusShutdown(tok); return 0;
}
