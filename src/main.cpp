//--------------------------------INTERNET DAS COISAS - PROFº LUCAS FELFOLDI------------------------------------
/*
AUTOR     : GUSTAVO DITTRICH
PROJETO   : Gateway WiFi-AP para LoRa (via UART)
VERSÃO    : 6.2 (Formato de envio LoRa)
COMENTARIOS : Este projeto cria uma rede Wi-Fi (Modo AP),
  recebe um "alvo" via página web (celular) e 
  retransmite esse alvo formatado (nomeDoDispositivo:ALVO\n) via LoRa.
*/
//_____________________________________________________________________________________________________________


// INCLUI BIBLIOTECAS------------------------------------------------------------------------------------------
#include <Arduino.h>
#include <esp_task_wdt.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_BME280.h>
#include <WiFi.h>
#include <WebServer.h>
#include <SPIFFS.h>

TaskHandle_t Task1;

// Segunda Porta Serial para o LoRa UART (RX2=16, TX2=17)
HardwareSerial LoRaSerial(2); 

//_____________________________________________________________________________________________________________

// <<< DEFINIÇÕES DA REDE WI-FI (AP) >>>
const char* ap_ssid = "Rede_Painel_ESP32"; 
const char* ap_password = "senha12345";  
WebServer server(80); // IP Padrão: 192.168.4.1

// Variável global para guardar o alvo recebido
String g_targetName = "NENHUM";
//_____________________________________________________________________________________________________________


// DEFINE PINOS DO HARDWARE (Seus pinos originais)-------------------------------------------------------------
#define LED_1  19
#define LED_2  18
#define LED_3  5
#define LED_4  4
#define LED_5  2
#define BT_1   35
#define BT_2   32
#define BT_3   27
#define BT_4   25
#define BT_5   26
#define POT    33
#define LDR    34
//_____________________________________________________________________________________________________________


//DECLARA VARIÁVEIS E CONSTANTES GLOBAIS ----------------------------------------------------------------------
float TEMPERATURA = 0.0;
float UMIDADE = 0.0;
float PRESSAO = 0.0;
float ALTITUDE = 0.0;
//_____________________________________________________________________________________________________________


// INICIALIZA OBJETOS ----------------------------------------------------------------------------------------
LiquidCrystal_I2C lcd(0x27, 16, 2);
Adafruit_BME280 bme;
//_____________________________________________________________________________________________________________

// DECLARA FUNÇÕES -------------------------------------------------------------------------------------------
float float_map(float x, float in_min, float in_max, float out_min, float out_max);
void loop_2();
void Task1code(void *pvParameters);
void LE_SENSOR();

// Funções para o Servidor Web
void handleRoot();
void handleCSS();
void handleSetTarget(); 
void handleNotFound();

// Protótipo da função (para evitar erros de compilação)
void sendFileFromSPIFFS(String path, String contentType);
//_____________________________________________________________________________________________________________


//CONFIGURAÇÃO DO SISTEMA -------------------------------------------------------------------------------------
void setup()
{
  Serial.begin(9600); // Inicia Serial USB (Monitor)

  // Inicialização do LoRa UART
  // Baud rate 9600. Se o seu módulo for diferente, mude aqui.
  LoRaSerial.begin(9600, SERIAL_8N1, 16, 17);
  Serial.println("Iniciando LoRa (UART) na Serial2...");

  //... (configuração de Pinos original) ...
  pinMode(LED_1, OUTPUT);
  pinMode(LED_2, OUTPUT);
  pinMode(LED_3, OUTPUT);
  pinMode(LED_4, OUTPUT);
  pinMode(LED_5, OUTPUT);
  pinMode(BT_1, INPUT);
  pinMode(BT_2, INPUT);
  pinMode(BT_3, INPUT);
  pinMode(BT_4, INPUT);
  pinMode(BT_5, INPUT);

  // Inicia o LCD
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Iniciando...");

  // Inicia o SPIFFS
  if (!SPIFFS.begin(true)) {
    Serial.println("Falha ao montar o SPIFFS!");
    lcd.clear(); lcd.print("ERRO SPIFFS!");
    return;
  }
  Serial.println("SPIFFS montado.");
  lcd.setCursor(0, 1); lcd.print("SPIFFS OK.");
  delay(1000);
 
  // Configurando o Ponto de Acesso (AP)
  lcd.clear();
  lcd.print("Criando Rede AP");
  Serial.println("\nConfigurando Ponto de Acesso (AP)...");
  WiFi.softAP(ap_ssid, ap_password);
  IPAddress myIP = WiFi.softAPIP(); 
  lcd.clear();
  lcd.print(ap_ssid);
  Serial.print("Rede Wi-Fi criada: "); Serial.println(ap_ssid);
  lcd.setCursor(0, 1);
  lcd.print(myIP);
  Serial.print("IP do Ponto de Acesso: "); Serial.println(myIP);
  delay (2000);
  lcd.clear();
  
  lcd.print("LoRa (UART) OK!");
  delay(1000);

  // Inicia a Tarefa 2 (Dual Core)
  xTaskCreatePinnedToCore(Task1code, "Task1", 10000, NULL, 0, &Task1, 0);

  // Inicia o BME280
  if(!bme.begin(0x76))
  {
    Serial.println("ERRO: BME280 não encontrado!");
    lcd.clear(); lcd.print(" ERRO: BME280 ");
    while (1);
  }
  Serial.println("Dispositivo pronto.");
  lcd.clear(); lcd.print("BME280 Pronto!");
  delay(2000);
  lcd.clear();

  // Configuração das rotas do servidor web
  server.on("/", HTTP_GET, handleRoot);           
  server.on("/style.css", HTTP_GET, handleCSS);   
  server.on("/set-target", HTTP_GET, handleSetTarget); 
  server.onNotFound(handleNotFound);

  server.begin(); // Inicia o servidor web
  Serial.println("Servidor HTTP iniciado.");
  lcd.setCursor(0, 0); // Limpa a linha
  lcd.print("Servidor HTTP OK");
  lcd.setCursor(0, 1);
  lcd.print("Aguardando Alvo");
}
//_____________________________________________________________________________________________________________


//LAÇO PRINCIPAL (Core 1) -------------------------------------------------------------------------------------
void loop()
{
  server.handleClient(); // Cuida das requisições web
  delay(10);
}
//_____________________________________________________________________________________________________________

//LAÇO SECUNDARIO (Core 0) ------------------------------------------------------------------------------------
void loop_2()
{
  LE_SENSOR(); // Continua lendo o sensor

  // <<< NOTA: Adicionei o display do sensor de volta. Estava faltando. >>>
  lcd.setCursor(0, 0);
  lcd.print("T:");
  lcd.print(TEMPERATURA, 1);
  lcd.print("C U:");
  lcd.print(UMIDADE, 1);
  lcd.print("%");
  // <<< FIM DA NOTA >>>

  // Atualiza o display LCD com o alvo
  lcd.setCursor(0, 1);
  lcd.print("ALVO: ");
  lcd.print(g_targetName); // Mostra o alvo recebido!

  // Limpa o resto da linha
  for (int i = 7 + g_targetName.length(); i < 16; i++) {
    lcd.print(" ");
  }
  
  delay(2000); 
}
//_____________________________________________________________________________________________________________


//-------------------------------------------------------------------------------------------------------------
// Funções que cuidam das requisições web
//-------------------------------------------------------------------------------------------------------------

// Rota "/"
void handleRoot() {
  sendFileFromSPIFFS("/index.html", "text/html");
}
// Rota "/style.css"
void handleCSS() {
  sendFileFromSPIFFS("/style.css", "text/css");
}

// <<< MODIFICADO: Rota "/set-target" (Formata a string antes de enviar) >>>
void handleSetTarget() {
  Serial.println("Recebida requisição /set-target (via WiFi)");
  
  if (server.hasArg("target")) {
    
    // 1. Pega o dado do WiFi e salva na variável global
    g_targetName = server.arg("target"); 
    Serial.print("Novo alvo definido: ");
    Serial.println(g_targetName);
    
    // 2. <<< MODIFICAÇÃO PRINCIPAL AQUI >>>
    // Cria a string no formato "nomeDoDispositivo:ALVO"
    String mensagemLoRaFormatada = "Distrito:" + g_targetName;
    
    Serial.print("Formatando e retransmitindo '");
    Serial.print(mensagemLoRaFormatada);
    Serial.println("' via LoRa (UART)...");
    
    lcd.setCursor(0, 1);
    lcd.print("Enviando LoRa..."); // Feedback visual no LCD
    
    // Envia a string FORMATADA pela Serial2 para o módulo LoRa.
    // O .println() adiciona o '\n' (quebra de linha) no final.
    LoRaSerial.println(mensagemLoRaFormatada); 
    
    Serial.println("Envio LoRa (UART) concluído.");

    // 3. Responde ao navegador que deu tudo certo
    server.send(200, "text/plain", "Alvo '" + g_targetName + "' recebido e retransmitido!");
    
  } else {
    // Responde ao navegador que deu erro
    Serial.println("Erro: /set-target chamado sem parametro 'target'");
    server.send(400, "text/plain", "Erro: parametro 'target' ausente.");
  }
}

// Rota 404
void handleNotFound() {
  Serial.println("Requisição para página não encontrada.");
  server.send(404, "text/plain", "404: Nao encontrado");
}

// Função genérica para enviar um arquivo do SPIFFS
void sendFileFromSPIFFS(String path, String contentType) {
  File file = SPIFFS.open(path, "r");
  if (!file) {
    Serial.println("Falha ao abrir o arquivo: " + path);
    server.send(404, "text/plain", "404: Arquivo Nao Encontrado");
    return;
  }
  server.streamFile(file, contentType);
  file.close();
  Serial.println("Arquivo enviado: " + path);
}
//-------------------------------------------------------------------------------------------------------------


//-------------------------------------------------------------------------------------------------------------
// FUNÇÕES AUXILIARES (Sem alteração)
//-------------------------------------------------------------------------------------------------------------
void Task1code(void *pvParameters)
{
  esp_task_wdt_init(3000, false);
  while (1) { loop_2(); }
}
float float_map(float x, float in_min, float in_max, float out_min, float out_max)
{
  return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}
void LE_SENSOR(){
  TEMPERATURA = bme.readTemperature();
  UMIDADE = bme.readHumidity();
  PRESSAO = bme.readPressure() / 100.0F;
  ALTITUDE = bme.readAltitude(1013.25);
}