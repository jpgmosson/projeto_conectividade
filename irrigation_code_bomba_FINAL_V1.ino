#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>

// --- Pino para o Relé (Bomba d'água) ---
const int relePin = 25; // Usando GPIO 25 (Pino seguro)

// --- Pinos dos Sensores ---
const int sensorUmidadePin = 34; // Sensor de umidade do solo
const int sensorNivelPin = 35;   // Sensor de nível do reservatório

// --- Wi-Fi ---
const char* ssid = "Mauricio";
const char* password = "E70B2048-m";

// --- LCD ---
LiquidCrystal_I2C lcd(0x27, 16, 2);
WiFiServer server(80);

// --- Calibração ---
int valorSeco = 0;
int valorMolhado = 4095;
int nivelVazio = 0;
int nivelCheio = 4095;
bool calibrado = false;

// --- Irrigação forçada ---
bool forcarIrrigacao = false;

// --- Flag para controle do início do sistema ---
bool sistemaIniciado = false;

// Função para ler média de várias leituras do sensor
int lerNivelEstavel(int pino, int leituras = 10, int delayMs = 50) {
  long soma = 0;
  for (int i = 0; i < leituras; i++) {
    soma += analogRead(pino);
    delay(delayMs);
  }
  return soma / leituras;
}

void conectarWiFi() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Conectando WiFi");
  WiFi.begin(ssid, password);
  int tentativas = 0;
  while (WiFi.status() != WL_CONNECTED && tentativas < 20) {
    delay(500);
    tentativas++;
    lcd.setCursor(0, 1);
    lcd.print("Tentativa: ");
    lcd.print(tentativas);
    lcd.print("   ");
  }
  lcd.clear();
  if (WiFi.status() == WL_CONNECTED) {
    lcd.print("WiFi Conectado!");
    delay(1500);
    Serial.print("ESP IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    lcd.print("Falha WiFi");
    delay(1500);
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(relePin, OUTPUT);
  digitalWrite(relePin, LOW); // Bomba desligada (Active-HIGH)

  lcd.init();
  lcd.backlight();

  conectarWiFi();
  server.begin();

  // --- Calibração da umidade ---
  Serial.println("Sensor seco -> pressione ENTER");
  lcd.setCursor(0, 0);
  lcd.print("Sensor seco->E");
  while (!Serial.available()) delay(100);
  valorSeco = analogRead(sensorUmidadePin);
  Serial.read();

  Serial.println("Sensor molhado -> pressione ENTER");
  lcd.setCursor(0, 0);
  lcd.print("Sensor molhado->E");
  while (!Serial.available()) delay(100);
  valorMolhado = analogRead(sensorUmidadePin);
  Serial.read();

  // --- Calibração do nível de água ---
  Serial.println("Nivel vazio -> pressione ENTER");
  lcd.clear();
  lcd.print("Nivel vazio->E");
  while (!Serial.available()) delay(100);
  nivelVazio = lerNivelEstavel(sensorNivelPin);
  Serial.read();

  Serial.println("Nivel cheio -> pressione ENTER");
  lcd.clear();
  lcd.print("Nivel cheio->E");
  while (!Serial.available()) delay(100);
  nivelCheio = lerNivelEstavel(sensorNivelPin);
  Serial.read();

  calibrado = true;

  // --- Confirmação final ---
  lcd.clear();
  Serial.println("Calibracao concluida!");
  Serial.println("Pressione ENTER para iniciar o sistema de irrigacao.");
  lcd.print("Press ENTER p/ini");

  while (!Serial.available()) {
    digitalWrite(relePin, LOW); // Mantém a bomba desligada
    delay(100);
  }
  Serial.read();
  sistemaIniciado = true;
  lcd.clear();
  lcd.print("Sistema iniciado!");
  delay(1500);
  lcd.clear();

  // --- Mensagem de confirmação no Serial ---
  Serial.println();
  Serial.println(">>> SISTEMA INICIADO - MONITORANDO SENSORES <<<");
  Serial.println();
}

void loop() {
  // Garante que bomba fica off até o sistema iniciar
  if (!sistemaIniciado) {
    digitalWrite(relePin, LOW);
    return;
  }

  // --- Leitura da umidade do solo ---
  int valor = analogRead(sensorUmidadePin);
  int umidade = map(valor, valorSeco, valorMolhado, 0, 100);
  umidade = constrain(umidade, 0, 100);

  // --- Leitura do nível de água ---
  int leituraNivel = analogRead(sensorNivelPin);
  int nivelPercentual = map(leituraNivel, nivelVazio, nivelCheio, 0, 100);
  nivelPercentual = constrain(nivelPercentual, 0, 100);

  bool irrigacao = false;

  // --- Lógica de irrigação ---
  if (forcarIrrigacao) {
    irrigacao = true;
  } else if (umidade <= 20) {
    irrigacao = true;
  } else {
    irrigacao = false;
  }

  // Controle do relé (Active-HIGH)
  digitalWrite(relePin, irrigacao ? HIGH : LOW);

  // --- Debug no Serial ---
  Serial.print("Umidade: ");
  Serial.print(umidade);
  Serial.print("% | Nivel: ");
  Serial.print(nivelPercentual);
  Serial.print("% | Irrigacao: ");
  Serial.println(irrigacao ? "ON" : "OFF");

  // --- LCD ---
  lcd.setCursor(0, 0);
  lcd.print("U:");
  lcd.print(umidade);
  lcd.print("% N:");
  lcd.print(nivelPercentual);
  lcd.print("%   ");
  lcd.setCursor(0, 1);
  lcd.print("Irrig: ");
  lcd.print(irrigacao ? "ON " : "OFF");
  lcd.print(forcarIrrigacao ? " F" : "  ");

  // --- Servidor Web ---
  WiFiClient client = server.available();
  if (client) {
    String request = client.readStringUntil('\r');
    client.flush();

    if (request.indexOf("/forcar?estado=1") != -1) forcarIrrigacao = true;
    if (request.indexOf("/forcar?estado=0") != -1) forcarIrrigacao = false;

    // JSON de status
    if (request.indexOf("/status") != -1) {
      String json = "{";
      json += "\"umidade\":" + String(umidade) + ",";
      json += "\"nivel\":" + String(nivelPercentual) + ",";
      json += "\"forcar\":" + String(forcarIrrigacao ? "true" : "false") + ",";
      json += "\"irrigacao\":" + String(irrigacao ? "true" : "false");
      json += "}";
      client.println("HTTP/1.1 200 OK");
      client.println("Content-Type: application/json");
      client.println("Connection: close");
      client.println();
      client.println(json);
      client.stop();
      return;
    }

    // Página principal (igual à original)
    String html = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Monitor de Irrigacao</title>
<script src="https://cdn.jsdelivr.net/npm/chart.js"></script>
<style>
body{font-family:Arial;text-align:center;margin:10px;background:#f5f5f5;}
h1{color:#2c3e50;}
.switch{position:relative;display:inline-block;width:60px;height:34px;}
.switch input{opacity:0;width:0;height:0;}
.slider{position:absolute;cursor:pointer;top:0;left:0;right:0;bottom:0;background-color:#ccc;transition:.4s;border-radius:34px;}
.slider:before{position:absolute;content:"";height:26px;width:26px;left:4px;bottom:4px;background-color:white;transition:.4s;border-radius:50%;}
input:checked + .slider{background-color:#4CAF50;}
input:checked + .slider:before{transform:translateX(26px);}
.umidade,.nivel{font-weight:bold;}
#statusIrrigacao{font-weight:bold;}
canvas{background:#ecf0f1;border:1px solid #bdc3c7;margin-top:20px;}
.graficos{display:flex; justify-content:space-around; flex-wrap:wrap;}
.grafico-container{width:45%;}
</style>
</head>
<body>
<h1>Monitor de Irrigacao</h1>
<p>Umidade do solo: <span class="umidade">--</span>%</p>
<p>Nivel do reservatorio: <span class="nivel">--</span>%</p>
<p>Irrigacao: <span id="statusIrrigacao">--</span></p>
<label class="switch">
<input type="checkbox" id="toggleIrrigacao" onchange="toggleIrrigacao(this.checked)">
<span class="slider"></span>
</label>

<div class="graficos">
  <div class="grafico-container">
    <canvas id="graficoUmidade" width="400" height="200"></canvas>
  </div>
  <div class="grafico-container">
    <canvas id="graficoNivel" width="400" height="200"></canvas>
  </div>
</div>

<script>
function toggleIrrigacao(estado){
  fetch('/forcar?estado=' + (estado?'1':'0'));
}

// Configuração gráfico de umidade
var ctxU = document.getElementById('graficoUmidade').getContext('2d');
var chartUmidade = new Chart(ctxU,{
  type:'line',
  data:{labels:[],datasets:[{label:'Umidade (%)',data:[],borderColor:'rgba(46,204,113,1)',backgroundColor:'rgba(46,204,113,0.2)',fill:true,tension:0.3}]},
  options:{responsive:true,animation:false,scales:{y:{min:0,max:100}}}
});

// Configuração gráfico de nível
var ctxN = document.getElementById('graficoNivel').getContext('2d');
var chartNivel = new Chart(ctxN,{
  type:'line',
  data:{labels:[],datasets:[{label:'Nivel (%)',data:[],borderColor:'rgba(52,152,219,1)',backgroundColor:'rgba(52,152,219,0.2)',fill:true,tension:0.3}]},
  options:{responsive:true,animation:false,scales:{y:{min:0,max:100}}}
});

setInterval(()=>{
  fetch('/status')
  .then(resp=>resp.json())
  .then(data=>{
    // Atualizar gráfico de umidade
    chartUmidade.data.labels.push('');
    chartUmidade.data.datasets[0].data.push(data.umidade);
    if(chartUmidade.data.labels.length>20){ chartUmidade.data.labels.shift(); chartUmidade.data.datasets[0].data.shift(); }
    chartUmidade.update();

    // Atualizar gráfico de nível
    chartNivel.data.labels.push('');
    chartNivel.data.datasets[0].data.push(data.nivel);
    if(chartNivel.data.labels.length>20){ chartNivel.data.labels.shift(); chartNivel.data.datasets[0].data.shift(); }
    chartNivel.update();

    // Atualizar textos e cores
    document.querySelector('.umidade').innerText = data.umidade;
    document.querySelector('.nivel').innerText = data.nivel;

    document.getElementById('toggleIrrigacao').checked = data.forcar;
    document.getElementById('statusIrrigacao').innerText = data.irrigacao ? "ON":"OFF";
    document.getElementById('statusIrrigacao').style.color = data.irrigacao ? "green":"red";

    let corU='green';
    if(data.umidade<=20) corU='red';
    else if(data.umidade<=50) corU='orange';
    document.querySelector('.umidade').style.color=corU;

    let corN='green';
    if(data.nivel<=20) corN='red';
    else if(data.nivel<=50) corN='orange';
    document.querySelector('.nivel').style.color=corN;
  });
},1000);
</script>
</body>
</html>
    )rawliteral";

    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: text/html");
    client.println("Connection: close");
    client.println();
    client.println(html);
    client.stop();
  }

  delay(1000);
}
