"""Runs the port on a Windows desktop of its own: no window appears, and the user's mouse and keyboard are left alone.

  from hidden import Game
  g = Game( "C:/Dev/gunman_check" )       a mod folder for tests: saves, cfg and screenshots are written into it
  print( g.do( "map city1a" ) )           a console command; gives back what the console printed
  print( g.end() )                        quits; gives back the exit code, "0x0" if all is well

Several can run at once, each in a mod folder of its own. Wait for a map with do( "status" ), and a moment for a "jpeg" to be written.
What is not killed stays: after an error in a script, end the hl2.exe with that folder on its command line.
"""
import ctypes as C,os,time,threading
from ctypes import wintypes as W
B='C:/Program Files (x86)/Steam/steamapps/common/Source SDK Base 2013 Singleplayer/hl2.exe'
U=C.WinDLL('user32',use_last_error=True); K=C.WinDLL('kernel32',use_last_error=True)
class SI(C.Structure): _fields_=[('cb',W.DWORD),('r',W.LPWSTR),('desk',W.LPWSTR),('title',W.LPWSTR)]+[(n,W.DWORD) for n in 'x y w h cx cy fill flags'.split()]+[('show',W.WORD),('r2',W.WORD),('r3',C.c_void_p),('i',W.HANDLE),('o',W.HANDLE),('e',W.HANDLE)]
class PI(C.Structure): _fields_=[('p',W.HANDLE),('t',W.HANDLE),('pid',W.DWORD),('tid',W.DWORD)]
class CD(C.Structure): _fields_=[('d',C.c_size_t),('n',W.DWORD),('p',C.c_char_p)]
U.CreateDesktopW.restype=W.HANDLE; U.CreateDesktopW.argtypes=[W.LPCWSTR,C.c_void_p,C.c_void_p,W.DWORD,W.DWORD,C.c_void_p]
U.SetThreadDesktop.argtypes=[W.HANDLE]
PROC=C.WINFUNCTYPE(W.BOOL,W.HWND,W.LPARAM); U.EnumDesktopWindows.argtypes=[W.HANDLE,PROC,W.LPARAM]
U.SendMessageTimeoutA.argtypes=[W.HWND,W.UINT,W.WPARAM,C.c_void_p,W.UINT,W.UINT,C.POINTER(C.c_size_t)]
K.CreateProcessW.argtypes=[W.LPCWSTR,W.LPWSTR,C.c_void_p,C.c_void_p,W.BOOL,W.DWORD,C.c_void_p,W.LPCWSTR,C.POINTER(SI),C.POINTER(PI)]
K.WaitForSingleObject.argtypes=[W.HANDLE,W.DWORD]; K.TerminateProcess.argtypes=[W.HANDLE,W.UINT]; K.GetExitCodeProcess.argtypes=[W.HANDLE,C.POINTER(W.DWORD)]
class Game:
    def __init__(s,mod,args='-windowed -w 640 -h 480 -multirun -nosound'):
        s.mod=mod; s.log=mod+'/console.log'; s.step=0; s.out=[]
        s.kept={}                                               # the game writes its settings when it ends: end() puts the old ones back
        for f in ('config.cfg','screen.txt'):
            try: s.kept[f]=open(f'{mod}/cfg/{f}','rb').read()
            except OSError: s.kept[f]=None
        s.name=f'gunmantest{os.getpid()}'; s.desk=U.CreateDesktopW(s.name,None,None,0,0x1FF,None)
        assert s.desk,C.get_last_error()
        assert U.SetThreadDesktop(s.desk),C.get_last_error()
        open(s.log,'a').close(); s.pos=os.path.getsize(s.log)
        line=f'"{B}" -game "{mod}" -novid -nomouse -console -condebug '.replace('/','\\')+args
        si=SI(); si.cb=C.sizeof(si); si.desk='winsta0\\'+s.name; pi=PI()
        assert K.CreateProcessW(None,C.create_unicode_buffer(line),None,None,False,0,None,os.path.dirname(B),C.byref(si),C.byref(pi)),C.get_last_error()
        s.h=pi.p; s.pid=pi.pid; t=time.time()
        while time.time()-t<40 and s.alive() and 'icon_replay_column' not in s.new(): time.sleep(.3)
        time.sleep(1.5); s.do('sv_cheats 1;cl_mouseenable 0;sensitivity 0')
    def alive(s): return K.WaitForSingleObject(s.h,0)==0x102
    def new(s): 
        with open(s.log,'rb') as f: f.seek(s.pos); return f.read().decode('latin1')
    def window(s):
        r=[]
        def f(h,_):
            q=W.DWORD(); U.GetWindowThreadProcessId(h,C.byref(q)); b=C.create_string_buffer(64); U.GetClassNameA(h,b,64)
            if q.value==s.pid and b.value==b'Valve001': r.append(h)
            return True
        U.EnumDesktopWindows(s.desk,PROC(f),0); return r[0] if r else None
    def do(s,c,limit=25):
        s.step+=1; mark=f'gmstep{s.pid}_{s.step}'; at=len(s.new()); cfg=f'gstep{s.pid}'
        open(f'{s.mod}/cfg/{cfg}.cfg','w').write(c+f'\necho {mark}\n')
        b=f'exec {cfg}'.encode()+b'\0'; cd=CD(0,len(b),b); a=C.c_size_t(0); t=time.time(); sent=False
        while time.time()-t<limit and s.alive():
            h=s.window()
            if not sent and h and U.SendMessageTimeoutA(h,0x4A,0,C.byref(cd),2,5000,C.byref(a)) and a.value: sent=True
            if mark in s.new()[at:]: break
            time.sleep(.03)
        r=s.new()[at:].split(mark)[0].strip(); s.out.append(r); return r
    def end(s):
        if s.alive(): s.do('quit',8)
        if K.WaitForSingleObject(s.h,15000)!=0: K.TerminateProcess(s.h,99); r='hung'
        else: c=W.DWORD(); K.GetExitCodeProcess(s.h,C.byref(c)); r=hex(c.value)
        try: os.remove(f'{s.mod}/cfg/gstep{s.pid}.cfg')
        except OSError: pass
        for f,d in s.kept.items():
            if d is not None: open(f'{s.mod}/cfg/{f}','wb').write(d)
            elif os.path.exists(f'{s.mod}/cfg/{f}'): os.remove(f'{s.mod}/cfg/{f}')
        return r
