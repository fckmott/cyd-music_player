import io, struct, subprocess, time, unicodedata
import urllib.parse, urllib.request
import serial
from PIL import Image, ImageOps

PORTA = '/dev/ttyUSB0'
BAUD = 921600
CAPA = 110
COMANDOS = ('previous', 'play-pause', 'next')
IGNORAR = 'brave'   # players ignorados (separe vários por vírgula: 'brave,chromium')

def limpa(txt):
    # a fonte da tela só mostra ASCII, então remove acentos
    return unicodedata.normalize('NFKD', txt).encode('ascii', 'ignore').decode()

def playerctl(*args):
    try:
        r = subprocess.run(['playerctl', '--ignore-player=' + IGNORAR, *args],
                           capture_output=True, text=True, timeout=3)
        return r.stdout.strip()
    except subprocess.TimeoutExpired:
        return ''

def estado():
    saida = playerctl('metadata', '--format', '{{title}}|{{artist}}|{{status}}')
    return limpa(saida) if saida else 'Nenhuma musica||Stopped'

def capa_rgb565(url):
    """Baixa a capa e devolve CAPA*CAPA*2 bytes em RGB565, ou None."""
    try:
        if url.startswith('file://'):
            with open(urllib.parse.unquote(url[7:]), 'rb') as f:
                dados = f.read()
        else:
            req = urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0'})
            dados = urllib.request.urlopen(req, timeout=5).read()
        img = Image.open(io.BytesIO(dados)).convert('RGB')
        img = ImageOps.fit(img, (CAPA, CAPA))
        out = bytearray()
        for r, g, b in img.getdata():
            out += struct.pack('<H', ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3))
        return bytes(out)
    except Exception as e:
        print('capa falhou:', repr(e))
        return None

def conecta():
    """Fica tentando até a CYD aparecer na porta serial."""
    ultimo_erro = ''
    while True:
        try:
            s = serial.Serial(PORTA, BAUD, timeout=0.1)
            time.sleep(2)   # abrir a serial reinicia a placa; espera ela subir
            print('serial conectada')
            return s
        except serial.SerialException as e:
            if str(e) != ultimo_erro:   # evita repetir a mesma mensagem
                print('serial falhou:', repr(e))
                ultimo_erro = str(e)
            time.sleep(3)

def roda(s):
    ultimo = ''
    ultima_capa = None
    proximo = 0

    while True:
        cmd = s.readline().decode(errors='ignore').strip()
        if cmd in COMANDOS:
            playerctl(cmd)
            proximo = time.time() + 0.15

        if time.time() >= proximo:
            atual = estado()
            if atual != ultimo:
                print('enviando:', atual)
                s.write((atual[:80] + '\n').encode())
                ultimo = atual
                time.sleep(0.15)   # deixa a placa terminar de desenhar o texto

            url = playerctl('metadata', 'mpris:artUrl')
            if url != ultima_capa:
                ultima_capa = url
                dados = capa_rgb565(url) if url else None
                if dados:
                    s.write(b'ART\n')
                    s.write(dados)
                else:
                    s.write(b'NOART\n')
            proximo = time.time() + 0.4

while True:
    s = conecta()
    try:
        roda(s)
    except (serial.SerialException, OSError) as e:
        print('conexao perdida:', repr(e))
        try:
            s.close()
        except Exception:
            pass
        time.sleep(2)