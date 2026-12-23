# Answers the search for consoles with three made-up ones, to try the home screen without a console.
import socket, select, sys
hosts=[('9302','616263646566','PS5','Consola salon',620,None),('9302','616263646567','PS5','Dormitorio',200,'Astro Demo'),('987','616263646569','PS4','Estudio',200,None)]
socks={}
for p in (9302,987):
    s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1); s.bind(('0.0.0.0',p)); socks[s]=str(p)
n=0
while True:
    r,_,_=select.select(list(socks),[],[],60)
    for s in r:
        d,a=s.recvfrom(2048); n+=1
        if n<4: print(a,d[:40],flush=True)
        for port,mac,typ,name,code,app in hosts:
            if port!=socks[s]: continue
            m=f"HTTP/1.1 {code} {'Ok' if code==200 else 'Server Standby'}\nhost-id:{mac.upper()}\nhost-type:{typ}\nhost-name:{name}\nhost-request-port:997\ndevice-discovery-protocol-version:{'00030010' if typ=='PS5' else '00020020'}\nsystem-version:08000001\n"
            if app: m+=f"running-app-name:{app}\nrunning-app-titleid:DEMO00001\n"
            s.sendto(m.encode(),a)
