#include <Servo.h>

Servo myservo;

int light = A1;
int brigtness;
int pos = 0;    

int state = 0;
int preState;

void setup() {
  myservo.attach(9); 
  myservo.write(5);
}

void loop() {
  brigtness = analogRead(light);

  if(brigtness > 900){
      state = 1;
    }else{
       state = 0;
    }

  if(state == 1 && preState == 0 ){
      myservo.write(80); //open
        delay(10);
    }else if (state == 0 && preState == 1){
       myservo.write(5); //close
         delay(10);
      }
      
preState = state;

}
