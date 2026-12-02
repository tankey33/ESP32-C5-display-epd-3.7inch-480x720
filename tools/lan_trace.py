"""Windows HueLeaf LAN baseline recorder; does not flash or change networking."""
import argparse, datetime as dt, ipaddress, json, locale, os, pathlib, re, subprocess, tempfile, threading, time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor

IP_RE = re.compile(r'(?:\bsta ip:\s*|\bSTA up\b.*?\bip=)(\d+\.\d+\.\d+\.\d+)', re.I)
GW_RE = re.compile(r'\bgw:\s*(\d+\.\d+\.\d+\.\d+)')
TICK_RE = re.compile(r'\((\d+)\)')
PS = 'powershell.exe'

def stamp(): return dt.datetime.now().astimezone().isoformat(timespec='milliseconds')
def decode(raw):
    for enc in ('utf-8-sig', 'gb18030', locale.getpreferredencoding(False)):
        try: return raw.decode(enc)
        except (UnicodeError, LookupError): pass
    return raw.decode('utf-8', 'replace')
def cmd(args, timeout=30):
    start = time.monotonic()
    try:
        p = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout, shell=False)
        return p.returncode, decode(p.stdout), round(time.monotonic()-start, 3)
    except subprocess.TimeoutExpired as e: return -1, decode(e.stdout or b'')+'\nTIMEOUT', round(time.monotonic()-start, 3)
    except OSError as e: return -2, str(e), round(time.monotonic()-start, 3)

def parse_ping(out):
    # Windows returns 0 for some destination-unreachable responses: require TTL.
    ok = bool(re.search(r'\bTTL\s*=', out, re.I))
    m = re.search(r'(?:time|时间|時間)\s*([=<])\s*(\d+)\s*ms', out, re.I)
    return ok, ((0.5 if m[1]=='<' and m[2]=='1' else int(m[2])) if m else None)

def parse_curl(out):
    m = re.search(r'HL_RESULT (\d{3}) (\d+) ([\d.]+)', out)
    return (int(m[1]), int(m[2]), float(m[3])) if m else (0, 0, None)

class Trace:
    def __init__(self, args, folder):
        self.args=args; self.folder=folder; self.lock=threading.RLock(); self.stop=threading.Event(); self.done=threading.Event()
        self.ip=args.ip; self.gateway=args.gateway; self.phase='unknown'; self.t0=time.monotonic(); self.rows=[]; self.events=[]; self.jobs=[]; self.tested=set(); self.pool=ThreadPoolExecutor(max_workers=4)
        self.serial_file=(folder/'serial.log').open('w', encoding='utf-8', buffering=1)
        self.timeline=(folder/'timeline.jsonl').open('w', encoding='utf-8', buffering=1)
    def log(self, kind, **kw):
        with self.lock:
            row=dict(ts=stamp(), elapsed=round(time.monotonic()-self.t0,3), kind=kind, phase=self.phase, **kw)
            self.timeline.write(json.dumps(row, ensure_ascii=False)+'\n'); self.rows.append(row)
            if kind in ('serial_event','error','http','phase','target'): print(json.dumps(row,ensure_ascii=False),flush=True)
            return row
    def serial_line(self,line):
        with self.lock:
            self.serial_file.write(f'{stamp()} {line}\n')
            m=IP_RE.search(line); gw=GW_RE.search(line)
            if gw: self.gateway=str(ipaddress.IPv4Address(gw[1]))
            if re.search(r'boot:0x.*SPI_FAST_FLASH_BOOT|app_init: App version:',line): self.phase='boot'
            if 'mode : sta' in line and 'softAP' not in line: self.phase='STA'
            if 'mode : sta' in line and 'softAP' in line: self.phase='APSTA'
            if re.search(r'mode : softAP',line): self.phase='AP'
            if 'SoftAP off, STA only' in line: self.phase='STA'
            if m:
                self.ip=str(ipaddress.IPv4Address(m[1]))
                if self.phase in ('unknown','boot'): self.phase='STA'
                self.log('target', ip=self.ip, source='serial', line=line)
            if any(k in line for k in ('STA disconnected','STA up','sta ip:','mode :','SoftAP','DHCP server started','QR http','DRF busy','Boot page shown','panic','Guru Meditation','watchdog','LAN_DEBUG','LAN_DBG','App version','同步结束','HTTP :80')):
                self.log('serial_event',line=line)
    def serial_reader(self):
        import serial
        while not self.stop.is_set():
            try:
                s=serial.Serial(port=None,baudrate=self.args.baud,timeout=.3,dsrdtr=False,rtscts=False)
                s.dtr=False; s.rts=False; s.port=self.args.port; s.open()
                self.log('serial_open',port=self.args.port)
                with s:
                    buf=b''
                    while not self.stop.is_set():
                        buf+=s.read(s.in_waiting or 1)
                        while b'\n' in buf:
                            line,buf=buf.split(b'\n',1); self.serial_line(line.decode('utf-8','replace').rstrip('\r'))
                        if len(buf)>65536: buf=b''
            except Exception as e:
                self.log('error',where='serial',message=str(e)); self.stop.wait(2)
    def ping_loop(self, which):
        while not self.stop.is_set():
            with self.lock: ip=self.gateway if which=='gateway' else ('192.168.4.1' if which=='hotspot' else self.ip); phase=self.phase
            if not ip: self.stop.wait(.2); continue
            ts=stamp(); t=time.monotonic(); rc,out,dur=cmd(['ping.exe','-n','1','-w','900',ip],3)
            ok,ms=parse_ping(out); self.log('ping',target=which,ip=ip,start=ts,start_phase=phase,ok=ok,ms=ms,rc=rc,output=out.strip())
            self.stop.wait(max(0,1-(time.monotonic()-t)))
    def request(self, ip, path, series):
        t=stamp(); phase=self.phase
        fd,p=tempfile.mkstemp(prefix='hueleaf-'); os.close(fd)
        try:
            rc,out,dur=cmd(['curl.exe','--noproxy','*','--connect-timeout','4','--max-time','15','-sS','-o',p,'-w','HL_RESULT %{http_code} %{size_download} %{time_total}',f'http://{ip}{path}'],18)
            status,size,secs=parse_curl(out); actual=os.path.getsize(p); valid=True
            if path in ('/api/status','/api/diag'):
                try: json.loads(pathlib.Path(p).read_bytes())
                except Exception: valid=False
            ok=rc==0 and status==200 and size>0 and actual==size and valid
            if ok and path=='/api/diag': (self.folder/('diag-'+ip+'.json')).write_bytes(pathlib.Path(p).read_bytes())
            self.log('http',ip=ip,path=path,series=series,start=t,start_phase=phase,rc=rc,status=status,bytes=size,seconds=secs,ok=ok,output=out.strip())
        finally: pathlib.Path(p).unlink(missing_ok=True)
    def probe_loop(self):
        # 10 paired requests per distinct observed STA address; repeat using fresh run per BOOT cycle.
        while not self.stop.is_set():
            with self.lock: ip=self.ip
            if not ip or ip in self.tested: self.stop.wait(.3); continue
            self.tested.add(ip)
            self.jobs.append(self.pool.submit(self.snapshot,ip))
            for i in range(10):
                for path in ('/','/api/status'):
                    if self.stop.is_set(): return
                    self.request(ip,path,f'pair-{i+1}')
                if self.stop.wait(.5): return
            self.request(ip,'/api/diag','existing-diag')
    def periodic(self):
        while not self.stop.is_set() and not self.ip: self.stop.wait(.2)
        start=time.monotonic(); i=0
        while not self.stop.is_set() and i<=10:
            ip=self.ip
            if ip: self.request(ip,'/api/status',f'periodic-{i}')
            i+=1; self.stop.wait(max(0,start+i*30-time.monotonic()))
    def snapshot(self,ip):
        for name,args in [('arp',['arp.exe','-a',ip]),('tcp80',[PS,'-NoProfile','-NonInteractive','-Command',f'Test-NetConnection -ComputerName {ip} -Port 80 | Format-List *']),('route',[PS,'-NoProfile','-NonInteractive','-Command',f'Find-NetRoute -RemoteIPAddress {ip} | Format-List *'])]:
            rc,out,d=cmd(args,25); self.log('snapshot',name=name,ip=ip,rc=rc,output=out)
    def hotspot_probe(self):
        while not self.stop.is_set():
            rc,out,d=cmd(['ping.exe','-n','1','-w','900','192.168.4.1'],3)
            if parse_ping(out)[0]:
                self.request('192.168.4.1','/','hotspot')
                self.request('192.168.4.1','/api/status','hotspot')
                return
            self.stop.wait(3)
    def host(self):
        for name,args in [('ipconfig',['ipconfig.exe','/all']),('routes',['route.exe','print','-4']),('netip',[PS,'-NoProfile','-NonInteractive','-Command','Get-NetIPConfiguration -All | Format-List *; Get-NetAdapter -IncludeHidden | Format-Table -AutoSize']),('wlan',['netsh.exe','wlan','show','interfaces'])]:
            rc,out,d=cmd(args,35); (self.folder/(name+'.txt')).write_text(out,encoding='utf-8'); self.log('host_snapshot',name=name,rc=rc)
    def run(self):
        targets=[self.serial_reader,lambda:self.ping_loop('sta'),lambda:self.ping_loop('gateway'),self.probe_loop,self.periodic,self.host]
        if self.args.hotspot:
            targets += [lambda:self.ping_loop('hotspot'),self.hotspot_probe]
        threads=[threading.Thread(target=x,daemon=True) for x in targets]
        for t in threads:t.start()
        print('Capture active. Release BOOT; power-cycle without BOOT if collecting startup, then long-press BOOT after initial page. Keep host on the router LAN.',flush=True)
        try: self.stop.wait(self.args.seconds)
        except KeyboardInterrupt: pass
        finally:
            self.stop.set()
            for t in threads:t.join(timeout=40)
            self.pool.shutdown(wait=True)
            self.summary(); self.serial_file.close(); self.timeline.close()
    def summary(self):
        pings=[r for r in self.rows if r['kind']=='ping']; https=[r for r in self.rows if r['kind']=='http']; result={'ping':{},'http':{},'limitations':['Phase is inferred from serial mode lines; unknown is not STA.','Five-minute stability and three cycles require complete separate captures.','Successful TCP/HTTP does not prove credential submission or power behavior.']}
        for target,ip,phase in sorted(set((r['target'],r['ip'],r['start_phase']) for r in pings)):
            a=[r for r in pings if (r['target'],r['ip'],r['start_phase'])==(target,ip,phase)]; ok=sum(r['ok'] for r in a); result['ping'][f'{target} {ip} {phase}']={'count':len(a),'ok':ok,'loss_pct':round(100*(len(a)-ok)/len(a),2)}
        for ip,path,series in sorted(set((r['ip'],r['path'], 'pair' if r['series'].startswith('pair-') else 'periodic' if r['series'].startswith('periodic-') else r['series']) for r in https)):
            a=[r for r in https if r['ip']==ip and r['path']==path and (r['series'].startswith(series+'-') or r['series']==series)]; ok=[r for r in a if r['ok']]; result['http'][f'{ip} {path} {series}']={'count':len(a),'ok':len(ok),'max_success_seconds':max((r['seconds'] for r in ok if r['seconds'] is not None),default=None),'under_3s':sum(r['seconds'] is not None and r['seconds']<3 for r in ok)}
        result['serial_errors']=sum(r['kind']=='error' for r in self.rows)
        result['dhcp_log_count']=sum(r['kind']=='serial_event' and 'DHCP server started' in r['line'] for r in self.rows)
        (self.folder/'summary.json').write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding='utf-8')
        print(json.dumps(result,ensure_ascii=False,indent=2),flush=True)

def main():
    p=argparse.ArgumentParser(); p.add_argument('--port',default='COM4'); p.add_argument('--baud',type=int,default=115200); p.add_argument('--seconds',type=int,default=420); p.add_argument('--ip'); p.add_argument('--gateway',default='192.168.11.1'); p.add_argument('--hotspot',action='store_true'); p.add_argument('--out',default='lan-traces'); p.add_argument('--self-test',action='store_true'); a=p.parse_args()
    if a.self_test:
        assert IP_RE.search('I (31822) esp_netif_handlers: sta ip: 192.168.11.173, mask: 255.255.255.0')[1]=='192.168.11.173'
        assert IP_RE.search('I (31822) wifi: STA up ssid="a" ip=192.168.11.173')[1]=='192.168.11.173'
        assert parse_ping('来自 192.168.11.173 的回复: 字节=32 时间=17ms TTL=64')==(True,17)
        assert parse_ping('Reply from 192.168.11.1: Destination host unreachable.')==(False,None)
        assert parse_curl('HL_RESULT 200 50825 1.250')==(200,50825,1.25)
        print('Parser self-tests passed'); return
    if a.ip: a.ip=str(ipaddress.IPv4Address(a.ip))
    a.gateway=str(ipaddress.IPv4Address(a.gateway))
    if a.seconds<180: p.error('Use at least 180 seconds.')
    if os.name!='nt': p.error('Live capture requires Windows; use --self-test for parser checks.')
    folder=pathlib.Path(a.out)/dt.datetime.now().strftime('%Y%m%d-%H%M%S-%f'); folder.mkdir(parents=True)
    Trace(a,folder).run()
if __name__=='__main__': main()
