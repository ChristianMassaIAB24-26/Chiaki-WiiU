#!/usr/bin/env python3
"""A made-up GitHub for the updater's tests: good, and wrong in every way the file <folder>/scenario says.
   usage: server.py <folder> <port>      makes its own certificates there (needs openssl)"""
import warnings; warnings.simplefilter('ignore')
import hashlib, json, os, pathlib, socket, ssl, subprocess, sys, threading, time
D = pathlib.Path(sys.argv[1]); PORT = int(sys.argv[2]); REPO = 'ChristianMassaIAB24-26/Chiaki-WiiU'
FILE = b'WUHB new program' + os.urandom(1500000)

def ssl_(*a): subprocess.run(['openssl', *a], check=True, cwd=D, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
def authority(name): ssl_('req', '-x509', '-sha256', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:P-384', '-pkeyopt', 'ec_param_enc:named_curve', '-nodes', '-days', '3650', '-subj', '/CN=' + name, '-keyout', name + '.key', '-out', name + '.pem')
def cert(name, ca, hosts, *when):
    ssl_('req', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:P-256', '-pkeyopt', 'ec_param_enc:named_curve', '-nodes', '-subj', '/CN=' + name, '-keyout', name + '.key', '-out', name + '.csr')
    (D / (name + '.ext')).write_text('subjectAltName=' + ','.join('DNS:' + h for h in hosts))
    if when:  # already expired
        (D / 'ca').mkdir(exist_ok=True); (D / 'ca/index').write_text(''); (D / 'ca/serial').write_text('01')
        (D / 'ca.cnf').write_text('[ca]\ndefault_ca=d\n[d]\ndatabase=ca/index\nserial=ca/serial\nnew_certs_dir=ca\ndefault_md=sha256\npolicy=p\nunique_subject=no\n[p]\ncommonName=supplied\n')
        ssl_('ca', '-batch', '-config', 'ca.cnf', '-cert', ca + '.pem', '-keyfile', ca + '.key', '-in', name + '.csr', '-out', name + '.pem', '-startdate', when[0], '-enddate', when[1], '-extfile', name + '.ext', '-notext')
    else: ssl_('x509', '-req', '-sha256', '-in', name + '.csr', '-CA', ca + '.pem', '-CAkey', ca + '.key', '-CAcreateserial', '-days', '30', '-extfile', name + '.ext', '-out', name + '.pem')
GITHUB = ['github.com', '*.github.com', '*.githubusercontent.com']
authority('good-ca'); authority('other-ca')
cert('github', 'good-ca', GITHUB); cert('wrong_host', 'good-ca', ['example.com']); cert('unknown_ca', 'other-ca', GITHUB); cert('expired', 'good-ca', GITHUB, '20200101000000Z', '20210101000000Z')

def ctx(name):
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain(D / (name + '.pem'), D / (name + '.key')); return c
CTX = {n: ctx(n) for n in ('github', 'wrong_host', 'unknown_ca', 'expired')}
try:
    CTX['tls11'] = ctx('github'); CTX['tls11'].minimum_version = CTX['tls11'].maximum_version = ssl.TLSVersion.TLSv1_1; CTX['tls11'].set_ciphers('ALL:@SECLEVEL=0')
except Exception: pass

def release(tag, name='chiaki.wuhb', draft=False, size=len(FILE), digest='sha256:' + hashlib.sha256(FILE).hexdigest(), url=None):
    return {'url': 'x', 'author': {'login': 'a "quoted" \\ name', 'id': 1, 'site_admin': False}, 'tag_name': tag, 'draft': draft, 'prerelease': True, 'body': 'Línea 1\r\nLínea 2 {"tag_name": "v99.0.0"} ]}', 'assets': [
        {'name': 'other.zip', 'size': 10, 'digest': None, 'uploader': {'name': 'chiaki.wuhb', 'a': [1, -2.5e3, {}, []]}, 'browser_download_url': 'https://github.com/%s/releases/download/%s/other.zip' % (REPO, tag)},
        {'uploader': {}, 'name': name, 'size': size, 'digest': digest, 'download_count': 0, 'browser_download_url': url or 'https://github.com/%s/releases/download/%s/%s' % (REPO, tag, name)}]}
LIST = [release('v0.1.0'), release('v9.1.9'), release('v9.2.0'), release('v9.10.0', draft=True), release('v9.11.0', name='chiaki.elf'), release('v9.12.0-beta'), release('nightly'),
        release('v9.13.0', digest=None), release('v9.14.0', url='https://github.com/somebody/else/releases/download/v9.14.0/chiaki.wuhb'), release('v9.15.0', size=10), {'tag_name': 'v9.16.0', 'assets': []}, release('v9.0.0')]
(D / 'list.json').write_text(json.dumps(LIST, indent=2, ensure_ascii=False))

def answer(s, path, host, sc):
    ok = b'HTTP/1.1 200 OK\r\nServer: x\r\nContent-Type: y\r\n'
    def whole(b, n=None): s.sendall(ok + b'content-length: %d\r\n\r\n' % (len(b) if n is None else n) + b)
    def to(u): s.sendall(b'HTTP/1.1 302 Found\r\nContent-Security-Policy: ' + b'p' * 3000 + b'\r\nLocation: ' + u.encode() + b'\r\nContent-Length: 0\r\n\r\n')
    if sc == 'silent': time.sleep(30); return
    if path.startswith('/repos/%s/releases' % REPO):
        body = json.dumps({'same': [release(os.environ['APP_VERSION'])], 'older': [release('v0.0.9')], 'empty': []}.get(sc, LIST), indent=1).encode()
        if sc == 'limit': s.sendall(b'HTTP/1.1 403 rate limit exceeded\r\nContent-Length: 2\r\n\r\n{}')
        elif sc == 'garbage': s.sendall(b'SSH-2.0-OpenSSH_9.9\r\n\r\n')
        elif sc == 'huge': whole(b' ' * 100, 3000000000)
        elif sc == 'cut': whole(body[:500], len(body))
        elif sc == 'chunked':
            s.sendall(ok + b'Transfer-Encoding: chunked\r\n\r\n')
            for i in range(0, len(body), 777): s.sendall(b'%x;x=1\r\n' % len(body[i:i + 777]) + body[i:i + 777] + b'\r\n')
            s.sendall(b'0\r\n\r\n')
        else: whole(body)
    elif host == 'github.com':
        assert path == '/%s/releases/download/v9.2.0/chiaki.wuhb' % REPO, path
        there = 'https://release-assets.githubusercontent.com/file?sig=' + 'x' * 900
        if sc == '404': s.sendall(b'HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n')
        else: to({'other_site': 'https://example.com/chiaki.wuhb', 'other_repo': 'https://github.com.example.com/x', 'plain_http': 'http://github.com/x', 'loop': 'https://github.com' + path}.get(sc, there))
    elif sc == 'bad_hash': whole(FILE[:-1] + bytes([FILE[-1] ^ 1]))
    elif sc == 'longer': whole(FILE + b'x')
    elif sc == 'cut': whole(FILE[:700000], len(FILE))
    elif sc == 'slow':
        s.sendall(ok + b'Content-Length: %d\r\n\r\n' % len(FILE))
        for i in range(0, len(FILE), 50000): s.sendall(FILE[i:i + 50000]); time.sleep(0.05)
    else: whole(FILE)

def serve(c):
    sc = (D / 'scenario').read_text()
    try:
        s = CTX.get(sc, CTX['github']).wrap_socket(c, server_side=True); d = b''
        while b'\r\n\r\n' not in d:
            x = s.recv(4096)
            if not x: return
            d += x
        head = d.decode().split('\r\n'); answer(s, head[0].split(' ')[1], next(l[6:] for l in head if l.startswith('Host: ')), sc); s.unwrap()
    except (OSError, ValueError): pass
    finally: c.close()
L = socket.create_server(('127.0.0.1', PORT)); (D / 'ready').write_text('')
while True: threading.Thread(target=serve, args=(L.accept()[0],), daemon=True).start()
