#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <ESP32Servo.h>
#include "ctype.h"
#include "time.h"


const char* ssid = "";               // Nome do Wi-Fi
const char* password = "";           // Senha do Wi-fi
const int wifiDelay = 500;           // Delay dos pontos da conexão (visual)
unsigned long lastWifiTime = 0;


const char* ntpServer = "pool.ntp.org";  // Server para pegar o horário atual
const long gmtOffset_sec = -10800;       // Offset do UTC em segundos (BRT = UTC/GMT - 3h)
const int daylightOffset_sec = 0;        // Offset do horário de verão


const int ONE_WIRE_BUS = 4;           // Pino do sensor de temperatura
OneWire oneWire(ONE_WIRE_BUS);        // Prepara uma instância oneWire para comunicar com qualquer outro dispositivo oneWire
DallasTemperature sensors(&oneWire);  // Passa uma referência oneWire para a biblioteca de temp


const String BOTtoken = "";  // Token do bot
const String CHAT_ID = "";   // ID do usuário

WiFiClientSecure client;                     // Implementa suporte para conexões seguras utilizando TLS
UniversalTelegramBot bot(BOTtoken, client);  // Inicia a comunicação com o bot


const int PH_PIN = 35;    // Pino do sensor de pH


Servo feeder;             // Declara o servo do alimentador
const int SERVO_PIN = 18; // Pino do servo do alimentador
int feederAng = 10;       // Ângulo da abertura do alimentador
int feederStartAng = 0;   // Ângulo inicial do alimentador


int botRequestDelay = 1000;    // Delay da checagem de mensagens novas
unsigned long lastTimeBotRan;  


int waterCheckRequestDelay = 900000;    // Delay da checagem da água (pH e temp)
unsigned long lastTimeWaterCheckRan;


String curTime;          // Guarda o tempo atual para checar se é hora de alimentar (HH:MM)
String lastTime = "";    // Guarda o último minuto para fins de delay da checagem do alimentador (HH:MM-1)


const int numOfFeedingTimes = 10;            // Número de horários de alimentação máximo
int feedingTimesToSet = 0;                   // Quantos horários de alimentação ainda precisam ser adicionados
String feedingTimesList[numOfFeedingTimes];  // Lista dos horários de alimentação


String message;             // Mensagem que o bot vai mandar
String text;                // Mensagem que o bot recebeu
String mode = "/default";   // Comando para definir qual comparação da mensagem será feita (Se o usuário está definindo os horários de alimentação, a comparação será diferente da feita quando ele inicia o bot)


float minPH = 6.5;
float maxPH = 7.5;
float minTemp = 20;
float maxTemp = 26;


void setup() {
  Serial.begin(115200);

  feeder.attach(SERVO_PIN);
  feeder.write(feederStartAng);

  sensors.begin();  // Inicia a biblioteca de temperatura


  // Conectando ao Wi-Fi
  WiFi.mode(WIFI_STA);
  client.setCACert(TELEGRAM_CERTIFICATE_ROOT);

  Serial.print("Conectando à ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    if (millis() > wifiDelay + lastWifiTime) {
      Serial.print(".");

      lastWifiTime = millis();
    }
  }

  Serial.println("");
  Serial.println("WiFi conectado.");
  Serial.println(WiFi.localIP());

  // Conectando ao server de horário
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
}

void loop() {
  if (millis() > lastTimeBotRan + botRequestDelay) {
    int feedingTimesToSetNewMessages = bot.getUpdates(bot.last_message_received + 1);

    while (feedingTimesToSetNewMessages) {
      Serial.println("Mensagem Recebida");
      handleNewMessages(feedingTimesToSetNewMessages);
      feedingTimesToSetNewMessages = bot.getUpdates(bot.last_message_received + 1);
    }

    lastTimeBotRan = millis();
  }


  curTime = getCurrentTime();

  if (curTime != lastTime) {
    Serial.println(curTime);

    for (int i = 0; i < numOfFeedingTimes; i++) {
      if (curTime == feedingTimesList[i]) {
        feed();

        break;
      }
    }

    lastTime = curTime;
  }

  if (millis() > lastTimeWaterCheckRan + waterCheckRequestDelay) {
    sensors.requestTemperatures();
    float temp = sensors.getTempCByIndex(0);

    if (temp < minTemp) {
      message = "*IMPORTANTE* \n\n";
      message += "A temperatura do seu aquário está menor do que a temperatura mínima definida! \n\n";
      message += "Seu peixe pode estar em perigo, cheque o aquário o quanto antes.";

      bot.sendMessage(CHAT_ID, message, "");
    }
    else if (temp > maxTemp) {
      message = "*IMPORTANTE* \n\n";
      message += "A temperatura do seu aquário está maior do que a temperatura máxima definida! \n\n";
      message += "Seu peixe pode estar em perigo, cheque o aquário o quanto antes.";

      bot.sendMessage(CHAT_ID, message, "");
    }

    if (curPH() < minPH) {
      message = "*IMPORTANTE* \n\n";
      message += "O pH do seu aquário está menor do que o pH mínimo definido! \n\n";
      message += "Seu peixe pode estar em perigo, cheque o aquário o quanto antes.";

      bot.sendMessage(CHAT_ID, message, "");
    }
    else if (curPH() > maxPH) {
      message = "*IMPORTANTE* \n\n";
      message += "O pH do seu aquário está maior do que o pH máximo definido! \n\n";
      message += "Seu peixe pode estar em perigo, cheque o aquário o quanto antes.";

      bot.sendMessage(CHAT_ID, message, "");
    }

    lastTimeWaterCheckRan = millis();
  } 
}

template <typename T>
void selectionSort(T array[], int n) {
  T temp;
  T min;
  int iMin;


  for (int i=0; i<n; i++) {
    min = array[i];
    iMin = i;
      for (int j=i+1; j<n; j++) {
        if (min > array[j]) {
          min = array[j];
          iMin = j;
        }
      }

      if (iMin != i) {
        temp = array[i];
        array[i] = array[iMin];
        array[iMin] = temp;
      }
    }
}

String getFeedingTimes() {
  Serial.println("FeedingTimes");

  String times = "";

  for (int i=0; i<numOfFeedingTimes; i++) {
    if (feedingTimesList[i].length() == 0)
      continue;

    times += feedingTimesList[i] + "\n";
  }

  return times;
}

void sendFeedingTimes() {
  message = "Horários de alimentação:\n\n";
  message += getFeedingTimes();

  bot.sendMessage(CHAT_ID, message, "");
}

void clearFeedingTimesList() {
  for (int i=0; i<numOfFeedingTimes; i++) 
      feedingTimesList[i] = "";
}

bool isNumeric(String s) {
  bool isNum = false;
  for (int i=0; i<s.length(); i++) {
    isNum = isDigit(s[i]);

    if (!isNum) {
      return false;
    }
  }

  return true;
}

bool isAuth(int i) {
  // Chat id of the requester
  String chat_id = String(bot.messages[i].chat_id);

  if (chat_id != CHAT_ID) {
    bot.sendMessage(chat_id, "Unauthorized user", "");
    return false;
  }

  return true;
}

String getTextMessage(int i) {
  text = bot.messages[i].text;
  Serial.println(text);
  text.trim();

  return text;
}

String getCurrentTime() {
  time_t t = now();

  hour = hour(t);
  min = minute(t);

  Serial.println(hour);
  Serial.println(min);

  String curTime = hour + ":" + min;

  Serial.println(curTime);

  return curTime;
}

void handleNewMessages(int feedingTimesToSetNewMessages) {
  Serial.println(String(feedingTimesToSetNewMessages));

  for (int i = 0; i < feedingTimesToSetNewMessages; i++) {
    if (!isAuth(i)) {
      continue;
    }

    text = getTextMessage(i);

    if (mode == "/config_pH") {
      compareConfigPH(text);
    }
    else if (mode == "/config_temp") {
      compareConfigTemp(text);
    }
    else if (mode == "/config_alim") {
      compareConfigAlim(text);
    }
    else if (mode == "/config_abert") {
      compareConfigOpen(text);
    }
    else if (mode == "/config_set_times") {
      compareConfigSetTimes(text);
    }
    else {
      compareStd(text);
    }
  }
}

void compareStd(String text, int i) {
  if (text == "/start") {
    start(i);
  }
  else if (text == "/pH_atual") {
    sendPH();
  }
  else if (text == "/temp_atual") {
    curTemp();
  }
  else if (text == "/lista_alim") {
    sendFeedingTimes();
  }
  else if (text == "/config_pH") {
    configPH();
  }
  else if (text == "/config_temp") {
    configTemp();
  }
  else if (text == "/config_alim") {
    configAlim();
  }
  else if (text == "/config_abert") {
    configOpen();
  }
  else if (text == "/info") {
    printInfo();
  }
}

void compareConfigPH(String text) {
  if (text == "x") {
    mode = "/default";
    bot.sendMessage(CHAT_ID, "*Cancelado*", "");

    return;
  }

  int hifenIndex = text.indexOf("-");

  if (hifenIndex == -1) {
    bot.sendMessage(CHAT_ID, "*Digite valores válidos com a formatação correta 'min-max'", "");
    return;
  }

  String pH1 = text.substring(0, hifenIndex);
  String pH2 = text.substring(hifenIndex + 1, text.length());

  if (!isNumeric(pH1) || !isNumeric(pH2)) {
    bot.sendMessage(CHAT_ID, "*Digite valores válidos com a formatação correta 'min-max'", "");

    return;
  }

  minPH = pH1.toFloat();
  maxPH = pH2.toFloat();

  if (minPH < 0 || maxPH > 14 || minPH > maxPH) {
    bot.sendMessage(CHAT_ID, "*Digite valores válidos com a formatação correta 'min-max'", "");
    return;
  }

  Serial.print(minPH);
  Serial.print(" ");
  Serial.println(maxPH);

  message = "Valores de pH redefinidos! \n\n";
  message += "PH mínimo: " + String(minPH);
  message += "\nPH máximo: " + String(maxPH);
  bot.sendMessage(CHAT_ID, message, "");

  mode = "/default";
}

void compareConfigTemp(String text) {
  if (text == "x") {
    mode = "/default";
    bot.sendMessage(CHAT_ID, "*Cancelado*", "");

    return;
  }

  int hifenIndex = text.indexOf("-");

  if (hifenIndex == -1) {
    bot.sendMessage(CHAT_ID, "*Digite valores válidos com a formatação correta 'min-max'", "");
    return;
  }

  String temp = text.substring(0, hifenIndex);
  minTemp = temp.toFloat();

  temp = text.substring(hifenIndex + 1, text.length());
  maxTemp = temp.toFloat();

  if (minTemp > maxTemp) {
    bot.sendMessage(CHAT_ID, "*Digite valores válidos com a formatação correta 'min-max'", "");
    return;
  }

  Serial.print(minTemp);
  Serial.print(" ");
  Serial.println(maxTemp);

  message = "Valores de temperatura redefinidos! \n\n";
  message += "Temp mínima: " + String(minTemp) + "°C";
  message += "\nTemp máxima: " + String(maxTemp) + "°C";
  bot.sendMessage(CHAT_ID, message, "");

  mode = "/default";
}

void compareConfigAlim(String text) {
  if (text == "x") {
    mode = "/default";
    bot.sendMessage(CHAT_ID, "*Cancelado*", "");

    return;
  }

  if (!isNumeric(text)) {
    bot.sendMessage(CHAT_ID, "*Digite um número válido", "");

    return;
  }

  int times = text.toInt();
  if (times > numOfFeedingTimes || times < 0) {
    bot.sendMessage(CHAT_ID, "*Digite um número válido", "");

    return;
  }

  clearFeedingTimesList();

  feedingTimesToSet = times;
  Serial.println(feedingTimesToSet);

  configSetTimes(feedingTimesToSet);

  mode = "/config_set_times";
}

void compareConfigSetTimes(String text) {
  // Checa se a formatação é válida
  if (text.length() != 5 || text.charAt(2) != ':') {
    bot.sendMessage(CHAT_ID, "*Digite um horário válido", "");

    return;
  }

  String stripHour = text.substring(0, 2);
  String stripMin = text.substring(3, 5);

  if (!isNumeric(stripHour) || !isNumeric(stripMin)) {
    bot.sendMessage(CHAT_ID, "*Digite um horário válido", "");

    return;
  }

  long hour = stripHour.toInt();
  long min = stripMin.toInt();

  // Checa se é um horário válido
  if (hour > 23l || min > 59l) {
    bot.sendMessage(CHAT_ID, "*Digite um horário válido", "");

    return;
  }

  feedingTimesList[feedingTimesToSet] = text;

  feedingTimesToSet--;

  if (feedingTimesToSet > 0) {
    configSetTimes(feedingTimesToSet);
  }
  else {
    selectionSort(feedingTimesList, numOfFeedingTimes);

    message = "Horários definidos!\n\n";
    message += getFeedingTimes();

    bot.sendMessage(CHAT_ID, message, "");

    mode = "/default";
  }
}

void compareConfigOpen(String text) {
  if (text == "x") {
    mode = "/default";
    bot.sendMessage(CHAT_ID, "*Cancelado*", "");

    return;
  }

  if (!isNumeric(text)) {
    bot.sendMessage(CHAT_ID, "*Digite um valor válido *sem símbolo de grau* (0-90°)", "");

    return;
  }
  
  int graus = text.toInt();

  if (graus < 0 || graus > 90) {
    bot.sendMessage(CHAT_ID, "*Digite um valor válido *sem símbolo de grau* (0-90°)", "");

    return;
  }

  Serial.println(graus);

  feederAng = graus;

  message = "Ângulo de abertura do alimentador redefinido! \n\n";
  message += "Novo ângulo: " + String(graus);
  bot.sendMessage(CHAT_ID, message, "");

  mode = "/default";
}

void start(int i) {
  String from_name = bot.messages[i].from_name;

  message = "Bom dia, " + from_name + ".\n";
  message += "Use um dos comandos à seguir:\n\n";
  message += "/pH_atual para ver o ph atual do aquário \n";
  message += "/temp_atual para ver a temperatura atual do aquário \n";
  message += "/lista_alim para ver os horários de alimentação atuais \n";
  message += "/config_pH para mudar os valores aceitáveis de pH \n";
  message += "/config_temp para mudar os valores aceitáveis de pH \n";
  message += "/config_alim para mudar os horários de alimentação \n";
  message += "/config_abert para mudar o grau de abertura do alimentador \n";
  message += "/info para ver as instruções \n";

  bot.sendMessage(CHAT_ID, message, "");
}

float curPH() {
  Serial.println("curPH");

  int buf[10];
  int bufDelay = 50;
  int lastBuf = 0;

  // Obtém 10 valores de amostra do sensor para suavizar o valor
  for (int i = 0; i < 10; i++) {
    buf[i] = analogRead(PH_PIN);

    while (millis() < bufDelay + lastBuf)
      ;

    lastBuf = millis();
  }

  selectionSort(buf, 10);          // Classifica o analógico de pequeno para grande

  unsigned long avgValue = 0;  // Armazena o valor médio do feedback do sensor

  for (int i = 2; i < 8; i++)  // Pega o valor médio de 6 amostras de centro
    avgValue += buf[i];

  float phValue = (float)avgValue * 3.3 / 4096 / 6;  // Converte o analógico em milivolt
  phValue = 3.5 * phValue;                           // Converte o milivolt em valor de pH

  return phValue;
}

void sendPH() {
  float pH = curPH();

  message = "O pH atual do aquário é " + String(pH);
  bot.sendMessage(CHAT_ID, message, "");
}

void curTemp() {
  sensors.requestTemperatures();
  float temp = sensors.getTempCByIndex(0);
  
  Serial.print("Temperatura: ");
  Serial.print(temp);
  Serial.println(" graus");

  message = "A temperatura atual do aquário é " + String(temp) + "°C";
  bot.sendMessage(CHAT_ID, message, "");
}

void configPH() {
  message = "Digite o valor mínimo e o máximo de pH aceitáveis em formato 'min-max' (Ex: 6.5-7.5) (ou digite 'x' para cancelar)";
  bot.sendMessage(CHAT_ID, message, "");

  mode = "/config_pH";
}

void configTemp() {
  message = "Digite a temperatura mínima e a máxima aceitáveis em formato 'min-max' (Ex: 20.5-26.5) (ou digite 'x' para cancelar)";
  bot.sendMessage(CHAT_ID, message, "");

  mode = "/config_temp";
}

void configAlim() {
  message = "Digite o número de vezes por dia que você deseja ligar o alimentador *até 10* (ou digite 'x' para cancelar)";
  bot.sendMessage(CHAT_ID, message, "");

  mode = "/config_alim";
}

void configSetTimes(int feedingTimesToSet) {
  message = "Digite um horário em formato 24h (hh:mm)";
  bot.sendMessage(CHAT_ID, message, "");

  mode = "/config_set_times";
}

void configOpen() {
  message = "Digite o novo grau de abertura do alimentador (0-90°) *sem símbolo de grau* (ou digite 'x' para cancelar) \n\nObs: Lembre-se de levar em conta o tamanho da ração e o tempo que o alimentador fica aberto (1s)";
  bot.sendMessage(CHAT_ID, message, "");

  mode = "/config_abert";
}

void feed() {
  Serial.println("Feed");

  feeder.write(feederStartAng + feederAng);

  int closeFeederDelay = 500;
  while (true) {
    if (millis() > closeFeederDelay) {
      feeder.write(feederStartAng);

      break;
    }
  }
}

void printInfo() {
  message = "Instruções: \n\n";
  message += "Configure o bot adequadamente, modificando os valores aceitáveis de pH e temperatura de acordo com a espécie e tamanho do seu peixe e definindo os horários de alimentação. \n\n";
  message += "Valores padrões setados: \n";
  message += "PH: 6.5-7.5 \n";
  message += "Temp: 20-26°C \n\n";
  message += "Abertura: 10° \n\n";
  message += "Se você tiver qualquer dúvida sobre os valores adequados, acesse o pdf: \n";
  message += "https://www.infoteca.cnptia.embrapa.br/bitstream/doc/1002652/1/fd3.pdf \n\n";
  message += "Esse projeto foi feito utilizando um esp32, um servo motor, um sensor de temperatura ds18b20 e um sensor de pH Arduino + módulo de leitura.";

  bot.sendMessage(CHAT_ID, message, "");
}
