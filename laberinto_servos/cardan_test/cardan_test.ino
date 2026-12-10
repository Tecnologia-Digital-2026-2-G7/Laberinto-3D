// Prueba de los dos servos del laberinto (ESP32-C3), controlada por el monitor serial a 115200.
//
//   S1 (GPIO0) inclina el MARCO   -> eje X
//   S2 (GPIO1) inclina el LABERINTO -> eje Y
//
// Comandos (escribir y Enter):
//   c          centrar los dos (90°)
//   x5  x-8    inclinar S1 a +5° / -8° (respecto al centro)
//   y3  y-12   inclinar S2
//   b          barrido: cada eje de -LIM a +LIM y vuelta
//   d          demo: círculo continuo (la canica daría vueltas); cualquier comando lo detiene
//   tx2  ty-3  ajustar el centro de S1 / S2 (si en 90° el laberinto no queda plano)
//   l20        cambiar el límite de inclinación (1-45°; con el cardán armado, NO pasar de 12)
//   v60        velocidad en °/s (5-300)
//   s          soltar los servos (sin señal, se mueven a mano)
//   p          estado
//
// Conexión: señal de S1 a GPIO0, señal de S2 a GPIO1. Los servos se alimentan del 5 V externo
// (con los condensadores); el GND de esa fuente TIENE que estar unido al GND de la ESP.

const int PIN_S1 = 0;               // en la PCB serán GPIO5 y GPIO6: cambiar aquí
const int PIN_S2 = 1;
const int FREQ = 50;                // servo: 50 Hz (periodo de 20 ms)
const int RES = 14;                 // 14 bits -> 16384 cuentas en 20 ms

float limite = 12;                  // ° de inclinación máxima a cada lado
float velocidad = 60;               // °/s
float centro[2] = {90, 90};         // ajuste fino del centro de cada servo
float actual[2] = {0, 0};           // inclinación actual (° respecto al centro)
float destino[2] = {0, 0};          // inclinación pedida
const int PINES[2] = {PIN_S1, PIN_S2};
bool activo = false;
bool demo = false;
uint32_t tPrev = 0;

uint32_t dutyDeAngulo(float ang) {
  float us = 500 + constrain(ang, 0, 180) * (2400 - 500) / 180.0;
  return (uint32_t)(us * ((1 << RES) - 1) / 20000);
}

void escribir(int i) {
  ledcWrite(PINES[i], dutyDeAngulo(centro[i] + actual[i]));
}

void activar() {
  if (activo) return;
  for (int i = 0; i < 2; i++) { ledcAttach(PINES[i], FREQ, RES); escribir(i); }
  activo = true;
}

void soltar() {
  for (int i = 0; i < 2; i++) { ledcWrite(PINES[i], 0); ledcDetach(PINES[i]); }
  activo = false;
  demo = false;
}

// Avanza 'actual' hacia 'destino' sin pasar de la velocidad: movimientos suaves, sin golpes de corriente.
void mover(float dt) {
  float paso = velocidad * dt;
  for (int i = 0; i < 2; i++) {
    float d = destino[i] - actual[i];
    actual[i] += constrain(d, -paso, paso);
    escribir(i);
  }
}

bool llego() {
  return fabs(destino[0] - actual[0]) < 0.05 && fabs(destino[1] - actual[1]) < 0.05;
}

// Espera a que los servos lleguen al destino (para el barrido).
void esperar() {
  uint32_t t = millis();
  while (!llego()) {
    uint32_t ahora = millis();
    mover((ahora - t) / 1000.0);
    t = ahora;
    delay(10);
  }
  delay(300);
}

// Lee un número con signo después del prefijo; devuelve false si no es un número válido.
bool numero(const String &s, float &v) {
  if (s.length() == 0 || s.length() > 6) return false;
  int ini = (s[0] == '-' || s[0] == '+') ? 1 : 0;
  if (ini == (int)s.length()) return false;
  for (int k = ini; k < (int)s.length(); k++) if (!isDigit(s[k]) && s[k] != '.') return false;
  v = s.toFloat();
  return true;
}

void estado() {
  Serial.printf("-> S1 %+.1f° (servo en %.1f°)  S2 %+.1f° (servo en %.1f°)  limite ±%.0f°  vel %.0f°/s  %s%s\n",
                destino[0], centro[0] + destino[0], destino[1], centro[1] + destino[1],
                limite, velocidad, activo ? "activo" : "SUELTO", demo ? "  DEMO" : "");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  activar();
  tPrev = millis();
  Serial.println("LISTO cardan_test  (c, x<n>, y<n>, b, d, tx<n>, ty<n>, l<n>, v<n>, s, p)");
  estado();
}

void loop() {
  uint32_t ahora = millis();
  float dt = (ahora - tPrev) / 1000.0;
  if (dt >= 0.02) {                 // cada 20 ms, igual que el periodo del servo
    tPrev = ahora;
    if (demo) {                     // círculo: S1 = seno, S2 = coseno, una vuelta cada 4 s
      float a = ahora / 4000.0 * TWO_PI;
      float r = min(limite, 8.0f);
      destino[0] = r * sin(a);
      destino[1] = r * cos(a);
    }
    if (activo) mover(dt);
  }

  if (!Serial.available()) return;
  String c = Serial.readStringUntil('\n');
  c.trim();
  c.toLowerCase();
  if (c.length() == 0) return;
  float v;
  bool ok = true;

  if (c != "p") demo = false;       // cualquier comando detiene la demo
  if (c == "c") {
    activar(); destino[0] = destino[1] = 0;
  } else if (c == "s") {
    soltar();
  } else if (c == "p") {
    // solo informa
  } else if (c == "d") {
    activar(); demo = true;
    Serial.println("Demo: círculo continuo. Cualquier comando la detiene.");
  } else if (c == "b") {
    activar();
    Serial.println("Barrido S1...");
    destino[1] = 0;
    destino[0] = -limite; esperar(); destino[0] = limite; esperar(); destino[0] = 0; esperar();
    Serial.println("Barrido S2...");
    destino[1] = -limite; esperar(); destino[1] = limite; esperar(); destino[1] = 0; esperar();
  } else if ((c[0] == 'x' || c[0] == 'y') && numero(c.substring(1), v)) {
    activar();
    int i = c[0] == 'x' ? 0 : 1;
    if (fabs(v) > limite) Serial.printf("Limitado a ±%.0f° (cambiar con l<n>)\n", limite);
    destino[i] = constrain(v, -limite, limite);
  } else if (c[0] == 't' && c.length() > 2 && (c[1] == 'x' || c[1] == 'y') && numero(c.substring(2), v)) {
    int i = c[1] == 'x' ? 0 : 1;
    centro[i] = constrain(90 + v, 60, 120);
    if (activo) escribir(i);
    Serial.printf("Centro de S%d en %.1f°\n", i + 1, centro[i]);
  } else if (c[0] == 'l' && numero(c.substring(1), v)) {
    limite = constrain(v, 1, 45);
    for (int i = 0; i < 2; i++) destino[i] = constrain(destino[i], -limite, limite);
  } else if (c[0] == 'v' && numero(c.substring(1), v)) {
    velocidad = constrain(v, 5, 300);
  } else {
    ok = false;
    Serial.printf("IGNORADO: '%s'\n", c.c_str());   // basura en el puerto: no mover
  }
  if (ok) estado();
}
