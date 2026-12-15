#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <LittleFS.h>

// Calibração do touch
const int X_MIN = 200, X_MAX = 3700;
const int Y_MIN = 240, Y_MAX = 3800;

// Cores da interface
const uint16_t BRANCO      = TFT_WHITE;
const uint16_t CINZA_CLARO = 0xC618;   // artista, anéis do disco
const uint16_t PRETO       = TFT_BLACK;

// Botões
const int BTN_Y = 278;
const int BTN_X[3] = {40, 120, 200};
const int BTN_R[3] = {24, 30, 24};
const char* CMD[3] = {"previous", "play-pause", "next"};

// Capa do álbum
const int CAPA_W = 110, CAPA_H = 110;
const int CAPA_X = 65,  CAPA_Y = 45;
uint16_t capa[CAPA_W * CAPA_H];

// Papel de parede (240x320 em RGB565, guardado na flash)
const char* WALL = "/wall.raw";
const size_t WALL_BYTES = 240UL * 320 * 2;
bool temFundo = false;

TFT_eSPI tft;
SPIClass tsSPI(VSPI);
XPT2046_Touchscreen ts(33, 36);

bool tocando = false;
unsigned long ultimoToque = 0;

// Redesenha uma área com o papel de parede (ou preto, se não houver)
void restaura(int x, int y, int w, int h) {
  if (temFundo) {
    File f = LittleFS.open(WALL, "r");
    if (f) {
      static uint16_t linha[240];
      for (int j = 0; j < h; j++) {
        f.seek(((y + j) * 240 + x) * 2);
        f.read((uint8_t*)linha, w * 2);
        tft.pushImage(x, y + j, w, 1, linha);
      }
      f.close();
      return;
    }
  }
  tft.fillRect(x, y, w, h, PRETO);
}

String fit(String s, int font, int maxW) {
  if (tft.textWidth(s, font) <= maxW) return s;
  while (s.length() > 1 && tft.textWidth(s + "...", font) > maxW) {
    s.remove(s.length() - 1);
  }
  return s + "...";
}

void drawDisco() {
  int cx = 120, cy = 100;
  tft.drawCircle(cx, cy, 55, BRANCO);
  tft.drawCircle(cx, cy, 54, BRANCO);
  tft.drawCircle(cx, cy, 42, CINZA_CLARO);
  tft.drawCircle(cx, cy, 30, CINZA_CLARO);
  tft.fillCircle(cx, cy, 12, BRANCO);
  tft.fillCircle(cx, cy, 4, PRETO);
}

void semCapa() {
  restaura(60, 40, 120, 120);
  drawDisco();
}

void recebeCapa() {
  size_t n = Serial.readBytes((uint8_t*)capa, sizeof(capa));
  if (n == sizeof(capa)) {
    restaura(60, 40, 120, 120);
    tft.pushImage(CAPA_X, CAPA_Y, CAPA_W, CAPA_H, capa);
    tft.drawRect(CAPA_X - 1, CAPA_Y - 1, CAPA_W + 2, CAPA_H + 2, BRANCO);
  }
}

void drawBotao(int i, bool pressionado) {
  int cx = BTN_X[i], cy = BTN_Y, r = BTN_R[i];
  uint16_t fundo = pressionado ? BRANCO : PRETO;
  uint16_t icone = pressionado ? PRETO : BRANCO;

  tft.fillCircle(cx, cy, r, fundo);
  tft.drawCircle(cx, cy, r, BRANCO);
  tft.drawCircle(cx, cy, r - 1, BRANCO);

  if (i == 0) {
    tft.fillRect(cx - 10, cy - 8, 3, 16, icone);
    tft.fillTriangle(cx + 9, cy - 9, cx + 9, cy + 9, cx - 6, cy, icone);
  } else if (i == 2) {
    tft.fillRect(cx + 7, cy - 8, 3, 16, icone);
    tft.fillTriangle(cx - 9, cy - 9, cx - 9, cy + 9, cx + 6, cy, icone);
  } else if (tocando) {
    tft.fillRect(cx - 9, cy - 10, 6, 20, icone);
    tft.fillRect(cx + 3, cy - 10, 6, 20, icone);
  } else {
    tft.fillTriangle(cx - 7, cy - 11, cx - 7, cy + 11, cx + 11, cy, icone);
  }
}

void drawBotoes() {
  for (int i = 0; i < 3; i++) drawBotao(i, false);
}

void drawFundo() {
  restaura(0, 0, 240, 320);
  tft.setTextColor(BRANCO);   // uma cor só = texto sem fundo, deixa o papel de parede aparecer
  tft.drawCentreString("NOW PLAYING", 120, 8, 2);
  tft.drawFastHLine(20, 30, 200, BRANCO);
  tft.drawFastHLine(20, 238, 200, BRANCO);
  drawDisco();
  drawBotoes();
}

// linha: titulo|artista|status
void atualiza(String linha) {
  int a = linha.indexOf('|');
  int b = linha.lastIndexOf('|');
  if (a < 0 || b == a) return;

  String titulo  = linha.substring(0, a);
  String artista = linha.substring(a + 1, b);
  bool novoTocando = linha.substring(b + 1) == "Playing";

  restaura(0, 165, 240, 65);
  tft.setTextColor(BRANCO);
  tft.drawCentreString(fit(titulo, 4, 230), 120, 170, 4);
  tft.setTextColor(CINZA_CLARO);
  tft.drawCentreString(fit(artista, 2, 230), 120, 205, 2);

  if (novoTocando != tocando) {
    tocando = novoTocando;
    drawBotao(1, false);
  }
}

// Recebe o papel de parede em blocos de 1 KB, confirmando cada bloco com 'K'
void recebeFundo() {
  File f = LittleFS.open(WALL, "w");
  if (!f) return;
  Serial.write((uint8_t)'K');   // pronto para receber

  static uint8_t buf[1024];
  size_t total = 0;
  while (total < WALL_BYTES) {
    size_t n = Serial.readBytes(buf, sizeof(buf));
    if (n == 0) break;          // timeout: o PC parou de enviar
    f.write(buf, n);
    total += n;
    Serial.write((uint8_t)'K');
  }
  f.close();

  temFundo = (total == WALL_BYTES);
  drawFundo();
  atualiza("Aguardando...||Stopped");
}

void setup() {
  Serial.setRxBufferSize(4096);
  Serial.begin(921600);
  Serial.setTimeout(2000);

  pinMode(21, OUTPUT);
  digitalWrite(21, HIGH);

  tft.init();
  tft.setRotation(2);       // vertical invertida (180°)
  tft.setSwapBytes(true);   // necessário para pushImage

  LittleFS.begin(true);     // na primeira vez formata a flash (leva alguns segundos)
  File f = LittleFS.open(WALL, "r");
  temFundo = f && f.size() == WALL_BYTES;
  if (f) f.close();

  tsSPI.begin(25, 39, 32, 33);
  ts.begin(tsSPI);
  ts.setRotation(2);        // touch acompanha a tela

  drawFundo();
  atualiza("Aguardando...||Stopped");
}

void loop() {
  if (Serial.available()) {
    String linha = Serial.readStringUntil('\n');
    linha.trim();
    if (linha == "ART")        recebeCapa();
    else if (linha == "NOART") semCapa();
    else if (linha == "FUNDO") recebeFundo();
    else if (linha.length())   atualiza(linha);
  }

  if (ts.touched() && millis() - ultimoToque > 300) {
    TS_Point p = ts.getPoint();
    int x = map(p.x, X_MIN, X_MAX, 0, 240);
    int y = map(p.y, Y_MIN, Y_MAX, 0, 320);

    if (y >= 240) {
      ultimoToque = millis();
      int i = (x < 80) ? 0 : (x < 160) ? 1 : 2;
      drawBotao(i, true);
      Serial.println(CMD[i]);
      delay(120);
      drawBotao(i, false);
    }
  }
}