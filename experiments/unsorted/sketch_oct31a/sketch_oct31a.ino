#define NOTE_D7 3322
#define NOTE_B4 2349
#define NOTE_C4 1047


int sensorPin = A0;
int sensorValue;

int brightest = 950;
int darkest = 800;
int trigger;

void setup() {
  Serial.begin(9600);
}

void loop() {
  sensorValue = analogRead(sensorPin);
  //Serial.println(sensorValue);

  if (sensorValue < darkest){
    trigger = 0; //off function
    }else{

    trigger = map(sensorValue, darkest, brightest, 1, 3);
    }
  if (trigger == 3){
    tone(8, NOTE_D7,50); //highest
  
  }else if (trigger == 2){
    tone(8,NOTE_B4,50); //middle

  }else if (trigger == 1){
    tone(8, NOTE_C4,50); //lowest

  }else{
    noTone(8);
    }
  Serial.println(trigger);

  delay(1000);

}
