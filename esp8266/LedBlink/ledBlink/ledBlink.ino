void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
}

void loop() {
  digitalWrite(LED_BUILTIN, LOW);   // Built-in LED ON (active-low on most ESP8266 boards)
  delay(1000);                      // Wait 1 second
  digitalWrite(LED_BUILTIN, HIGH);  // Built-in LED OFF
  delay(1000);                      // Wait 1 second
}