import struct, subprocess, sys, time
import serial
from PIL import Image, ImageOps, ImageEnhance

PORTA = '/dev/ttyUSB0'
BAUD = 921600
W, H = 240, 320
BRILHO = 0.45    # 1 = original, menor = mais escuro (o texto verde precisa de contraste)
BLOCO = 1024

if len(sys.argv) != 2:
    sys.exit('uso: python3 fundo.py caminho/da/imagem')

# imagem -> 240x320, cores originais, só escurecida
img = Image.open(sys.argv[1]).convert('RGB')
img = ImageOps.fit(img, (W, H))   # corta no centro
img = ImageEnhance.Brightness(img).enhance(BRILHO)
dados = b''.join(
    struct.pack('<H', ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3))
    for r, g, b in img.getdata()
)

# libera a porta: para o serviço enquanto envia
subprocess.run(['systemctl', '--user', 'stop', 'cyd-player'])
try:
    s = serial.Serial(PORTA, BAUD, timeout=30)
    time.sleep(2)               # abrir a serial reinicia a placa
    s.reset_input_buffer()

    def espera():
        while True:
            b = s.read(1)
            if not b:
                sys.exit('a placa nao respondeu')
            if b == b'K':
                return

    s.write(b'FUNDO\n')
    espera()
    for i in range(0, len(dados), BLOCO):
        s.write(dados[i:i + BLOCO])
        espera()
    s.close()
    print('papel de parede enviado')
finally:
    subprocess.run(['systemctl', '--user', 'start', 'cyd-player'])