#include <Adafruit_PWMServoDriver.h>



#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include "Queue.hpp"
#include "MotorController.hpp"
#include <SoftwareSerial.h>
#include <U8g2lib.h>


// SH1106 1.3寸 OLED (I2C 地址默认 0x3C, 与 PCA9685 的 0x40 共用 I2C 总线)
U8G2_SH1106_128X64_NONAME_1_HW_I2C u8g2(U8G2_R1, U8X8_PIN_NONE);  // R1=竖屏 (buffer横条→物理竖条)

int pinBuzzer = 4;
SoftwareSerial mySerial(2,3);

/// Define pin-mapping
// -- -- -- -- -- -- -- -- -- -- -- -- -- --
#define DIRECTION_L_PIN 12           // Motor direction pins
#define DIRECTION_R_PIN 13
#define PWM_SPEED_L_PIN 10           // Motor PWM pins
#define PWM_SPEED_R_PIN 11
#define BRAKE_L_PIN  9               // Motor brake pins
#define BRAKE_R_PIN  8
#define SERVO_ENABLE_PIN 7          // Servo shield output enable pin





/// Define other constants
// -- -- -- -- -- -- -- -- -- -- -- -- -- --
#define NUMBER_OF_SERVOS 7        // Number of servo motors
#define SERVO_UPDATE_TIME 10      // Time in milliseconds of how often to update servo and motor positions
#define SERVO_OFF_TIME 6000       // Turn servo motors off after 6 seconds
#define CONTROLLER_THRESHOLD 1    // The minimum error which the dynamics controller tries to achieve
#define MAX_SERIAL_LENGTH 5       // Maximum number of characters that can be received



/// Instantiate Objects
// -- -- -- -- -- -- -- -- -- -- -- -- -- --
// Servo shield controller class - assumes default address 0x40
Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver();

// Set up motor controller classes
MotorController motorL(DIRECTION_L_PIN, PWM_SPEED_L_PIN, BRAKE_L_PIN, false);
MotorController motorR(DIRECTION_R_PIN, PWM_SPEED_R_PIN, BRAKE_R_PIN, false);

// Queue for animations - buffer is defined outside of the queue class
// so that the compiler knows how much dynamic memory will be used
struct animation_t {
	uint16_t timer;
	int8_t servos[NUMBER_OF_SERVOS]; 
};

#define QUEUE_LENGTH 40
animation_t buffer[QUEUE_LENGTH];
Queue <animation_t> queue(QUEUE_LENGTH, buffer);


/// Motor Control Variables
// -- -- -- -- -- -- -- -- -- -- -- -- -- --
int pwmspeed = 255;
int moveValue = 0;
int turnValue = 0;
int turnOffset = 0;
int motorDeadzone = 0;


/// Runtime Variables
// -- -- -- -- -- -- -- -- -- -- -- -- -- --
unsigned long lastTime = 0;
unsigned long animeTimer = 0;
unsigned long motorTimer = 0;
unsigned long updateTimer = 0;
bool autoMode = false;

// Forward sequence state machine (triggered by sending "Y" without number)
#define FW_IDLE   0
#define FW_ACCEL  1   // Y50, 100ms 起步加速
#define FW_CRUISE 2   // Y100, 500ms + 2000ms 全速前进
uint8_t  fwState = FW_IDLE;
unsigned long fwTimer = 0;

// Backward sequence state machine (triggered by sending "M" without number)
#define BW_IDLE   0
#define BW_ACCEL  1   // Y-50, 100ms 起步后退
#define BW_CRUISE 2   // Y-100, 500ms + 2000ms 全速后退
uint8_t  bwState = BW_IDLE;
unsigned long bwTimer = 0;

// Turn sequence state machine (J = left turn, K = right turn)
#define TURN_IDLE   0
#define TURN_ACTIVE 1
uint8_t  turnState = TURN_IDLE;
bool     turnDir = 0;  // 0=left, 1=right
unsigned long turnTimer = 0;

// Salute sequence state machine (triggered by "P")
#define SALUTE_IDLE  0
#define SALUTE_T50   1   // T50, 100ms
#define SALUTE_R90   2   // R90, 100ms
#define SALUTE_L5    3   // L5,  100ms
#define SALUTE_G80   4   // G10 → done
uint8_t  saluteState = SALUTE_IDLE;
unsigned long saluteTimer = 0;

// Nod sequence state machine (triggered by "N", loops 10x)
#define NOD_IDLE  0
#define NOD_UP    1   // T10, 100ms
#define NOD_DOWN  2   // T70, 100ms
uint8_t  nodState = NOD_IDLE;
uint8_t  nodCount = 0;  // cycles done (0-1 = 2 total)
unsigned long nodTimer = 0;

// Shake sequence state machine (triggered by "H", loops 10x)
#define SHAKE_IDLE  0
#define SHAKE_LEFT  1   // G10, 100ms
#define SHAKE_RIGHT 2   // G90, 100ms
uint8_t  shakeState = SHAKE_IDLE;
uint8_t  shakeCount = 0;
unsigned long shakeTimer = 0;

// H 链：摇头结束后依次执行 j→l→k→i 眼部动作
#define CHAIN_IDLE  0
#define CHAIN_PAUSE 1   // 摇头后歇 300ms
#define CHAIN_J     2   // 左眼斜
#define CHAIN_L     3   // 右眼斜
#define CHAIN_K     4   // 回中
#define CHAIN_I     5   // 悲伤眼
uint8_t  chainState = CHAIN_IDLE;
unsigned long chainTimer = 0;

// Dance sequence (D = dance, loops 5x, 8 steps per cycle)
#define DANCE_IDLE   0
#define DANCE_L80    1   // L80, 500ms
#define DANCE_R80    2   // R80, 500ms
#define DANCE_G80    3   // G80, 300ms
#define DANCE_X100   4   // X100, 300ms
#define DANCE_L10    5   // L10, 500ms
#define DANCE_R10    6   // R10, 500ms
#define DANCE_G20    7   // G20, 300ms
#define DANCE_XM100  8   // X-100, 300ms
uint8_t  danceState = DANCE_IDLE;
uint8_t  danceCycle = 0;
unsigned long danceTimer = 0;

// Serial Parsing
// -- -- -- -- -- -- -- -- -- -- -- -- -- --
char firstChar;
char serialBuffer[MAX_SERIAL_LENGTH];
uint8_t serialLength = 0;
bool serialSource = 0;  // 0=硬件串口(USB), 1=软件串口(引脚2/3)


// ****** SERVO MOTOR CALIBRATION *********************
// Servo Positions:  Low,High
int preset[][2] =  {{718,382},  // head rotation
                    {295,618},  // neck top
                    {360,570},  // neck bottom
                    {345,450},  // eye right
                    {400,290},  // eye left
                    {160,465},  // arm left
                    {658,368}}; // arm right
// *****************************************************


// Servo Control - Position, Velocity, Acceleration
// -- -- -- -- -- -- -- -- -- -- -- -- -- --
// Servo Pins:	     0,   1,   2,   3,   4,   5,   6,   -,   -
// Joint Name:	  head,necT,necB,eyeR,eyeL,armL,armR,motL,motR
float curpos[] = { 248, 560, 140, 475, 270, 250, 290, 180, 180};  // Current position (units)
float setpos[] = { 248, 560, 140, 475, 270, 250, 290,   0,   0};  // Required position (units)
float curvel[] = {   0,   0,   0,   0,   0,   0,   0,   0,   0};  // Current velocity (units/sec)
float maxvel[] = { 500, 400, 500,2400,2400, 600, 600, 255, 255};  // Max Servo velocity (units/sec)
float accell[] = { 350, 300, 480,1800,1800, 500, 500, 800, 800};  // Servo acceleration (units/sec^2)



// -------------------------------------------------------------------
/// Initial setup
// -------------------------------------------------------------------

void setup() {

	// Output Enable (EO) pin for the servo motors
	pinMode(SERVO_ENABLE_PIN, OUTPUT);
	digitalWrite(SERVO_ENABLE_PIN, HIGH);

	// Communicate with servo shield (Analog servos run at ~60Hz)
	pwm.begin();
	pwm.setPWMFreq(60);

	// Turn off servo outputs
	for (int i = 0; i < NUMBER_OF_SERVOS; i++) {
		pwm.setPin(i, 0);
	}

	// Initialize serial communication for debugging
	Serial.begin(115200);
  mySerial.begin(115200);
 
	Serial.println(F("--- Wall-E Control Sketch ---"));

	randomSeed(analogRead(0));

	// Check if servo animation queue is working, and move servos to known starting positions
	if (queue.errors()) Serial.println(F("Error: Unable to allocate memory for servo animation queue"));
	
	// Soft start the servo motors
	Serial.println(F("Starting up the servo motors"));
	digitalWrite(SERVO_ENABLE_PIN, LOW);
	playAnimation(0);
	softStart(queue.pop(), 3500);

	// --- 开机自检：运行 A1 眨眼动画 ---
	Serial.println(F("Running bootup animation A1"));
	playAnimation(1);
	lastTime = micros();  // 初始化时间基准，避免 dt 跳变
	while (queue.size() > 0) {
		manageAnimations();
		unsigned long now = micros();
		float dt = (now - lastTime) / 1000.0;
		lastTime = now;
		manageServos(dt);
		delay(10);
	}



	Serial.println(F("Startup complete; entering main loop"));
  pinMode(pinBuzzer,OUTPUT);
  long frequency = 311;
  tone(pinBuzzer,frequency);
  delay(650);
  tone(pinBuzzer,1046);
  delay(500);
  noTone(pinBuzzer);
  delay(2000);
  tone(pinBuzzer,523);
  delay(300);
  tone(pinBuzzer,587);
  delay(300);
  tone(pinBuzzer,659);
  delay(300);
  tone(pinBuzzer,698);
  delay(300);
  tone(pinBuzzer,784);
  delay(300);
  tone(pinBuzzer,880);
  delay(300);
  tone(pinBuzzer,988);
  delay(300);
  noTone(pinBuzzer);
  delay(1000);





	// --- 初始化 OLED 显示屏 (竖屏 R1) ---
	u8g2.begin();
	u8g2.setContrast(128);
	u8g2.firstPage();
	do {
 // 左上角太阳
    int sunX = 12;
    int sunY = 12;
    int coreR = 4;
    int ray = 7;
    u8g2.drawDisc(sunX, sunY, coreR);
    u8g2.drawLine(sunX, sunY-ray, sunX, sunY+ray);
    u8g2.drawLine(sunX-ray, sunY, sunX+ray, sunY);
    u8g2.drawLine(sunX-ray, sunY-ray, sunX+ray, sunY+ray);
    u8g2.drawLine(sunX-ray, sunY+ray, sunX+ray, sunY-ray);

    // 电池框：纵向几乎占满64高度，横向贴屏幕右侧
    int batX = 28;
    int batY = 10;
    int batW = 98;
    int batH = 125;
    u8g2.drawFrame(batX, batY, batW, batH);
    // 电池正极凸起
    u8g2.drawBox(batX + batW/2 - 12, batY - 6, 24, 6);

    // 改为10层格子，跳过第0格（最顶部一格空），填充1~9共9格
    int totalLayer = 10;
    int space = 4; // 格子间隙缩小，适配10格高密度
    int singleH = (batH - space * (totalLayer - 1)) / totalLayer;
    // i从1开始，不绘制最上方第一格
    for(int i = 2; i < totalLayer; i++){
      int yPos = batY + 2 + i * (singleH + space);
      u8g2.drawBox(batX + 2, yPos, batW - 4, singleH - 1);
		}
	} while (u8g2.nextPage());

}

// -------------------------------------------------------------------
/// Read input from serial port
///
/// This function reads incoming characters in the serial port
/// and inserts them into a buffer to be processed later.
// -------------------------------------------------------------------

void readSerial() {

	// Read incoming byte
  int inchar = -1;

  // 优先从软件串口 (mySerial, 引脚2/3) 读取命令
  if (mySerial.available()) {
    inchar = mySerial.read();
    serialSource = 1;
  }
  // 如果软件串口没有数据，回退到硬件串口 (USB)
  else if (Serial.available()) {
    inchar = Serial.read();
    serialSource = 0;
  }



	// If the string has ended, evaluate the serial buffer
	if (inchar == '\n' || inchar == '\r') {

		if (serialLength > 0) evaluateSerial();
		serialBuffer[0] = 0;
		serialLength = 0;

	// Otherwise add to the character to the buffer
	} else {
		if (serialLength == 0) firstChar = inchar;
		else {
			serialBuffer[serialLength-1] = inchar;
			serialBuffer[serialLength] = 0;
		}
		serialLength++;

		// To prevent overflows, evalute the buffer if it is full
		if (serialLength == MAX_SERIAL_LENGTH) {
			evaluateSerial();
			serialBuffer[0] = 0;
			serialLength = 0;
		}
	}
}



// -------------------------------------------------------------------
/// Evaluate input from serial port
///
/// Parse the received serial message which is stored in
/// the "serialBuffer" filled by the "readSerial()" function
// -------------------------------------------------------------------

void evaluateSerial() {

	// Evaluate integer number in the serial buffer
	int number = atoi(serialBuffer);


	if (serialSource) {
		mySerial.print(firstChar); mySerial.println(number);
		Serial.print(F("[mySerial] ")); Serial.print(firstChar); Serial.println(number);
	} else {
		Serial.print(firstChar); Serial.println(number);
		mySerial.print(F("[Serial] ")); mySerial.print(firstChar); mySerial.println(number);
	}


	// Motor Inputs and Offsets
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --
	if      (firstChar == 'X' && number >= -100 && number <= 100) { turnValue = int(number * 2.55); fwState = FW_IDLE; bwState = BW_IDLE; }       // Left/right control
	else if (firstChar == 'Y' && serialLength == 1) startForwardSequence();                                                      // "Y" alone → auto forward sequence
	else if (firstChar == 'Y' && number >= -100 && number <= 100) { moveValue = int(number * 2.55); fwState = FW_IDLE; bwState = BW_IDLE; }        // Forward/reverse control
	else if (firstChar == 'S' && number >= -100 && number <= 100) turnOffset = number;                  // Steering offset
	else if (firstChar == 'O' && number >=    0 && number <= 250) motorDeadzone = int(number);          // Motor deadzone offset


	// Animations
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --
	else if (firstChar == 'A') playAnimation(number);


	// Autonomous servo mode
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --
		else if (firstChar == 'M' && serialLength == 1) startBackwardSequence();                                                      // "M" alone → auto backward sequence
	else if (firstChar == 'M' && number == 0) autoMode = false;
	else if (firstChar == 'M' && number == 1) autoMode = true;

		// Turn sequences (J = left, K = right)
		else if (firstChar == 'J' && serialLength == 1) startTurnSequence(0);     // "J" alone → auto left turn
		else if (firstChar == 'K' && serialLength == 1) startTurnSequence(1);     // "K" alone → auto right turn

		// Salute pose (P = salute)
		else if (firstChar == 'P' && serialLength == 1) startSalute();             // "P" alone → salute pose

		// Nod (N = nod 点头, loops 10x)
		else if (firstChar == 'N' && serialLength == 1) startNod();                // "N" alone → nod 2x

		// Shake (H = head shake 摇头, loops 10x)
		else if (firstChar == 'H' && serialLength == 1) startShake();              // "H" alone → shake 2x

		// Dance (D = dance 跳舞, loops 5x)
		else if (firstChar == 'D' && serialLength == 1) startDance();              // "D" alone → dance 5x



	// Manual servo control
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --
	else if (firstChar == 'L' && number >= 0 && number <= 100) {   // Move left arm
		autoMode = false;
		queue.clear();
		setpos[5] = int(number * 0.01 * (preset[5][1] - preset[5][0]) + preset[5][0]);
	} else if (firstChar == 'R' && number >= 0 && number <= 100) { // Move right arm
		autoMode = false;
		queue.clear();
		setpos[6] = int(number * 0.01 * (preset[6][1] - preset[6][0]) + preset[6][0]);
	} else if (firstChar == 'B' && number >= 0 && number <= 100) { // Move neck bottom
		autoMode = false;
		queue.clear();
		setpos[2] = int(number * 0.01 * (preset[2][1] - preset[2][0]) + preset[2][0]);
	} else if (firstChar == 'T' && number >= 0 && number <= 100) { // Move neck top
		autoMode = false;
		queue.clear();
		setpos[1] = int(number * 0.01 * (preset[1][1] - preset[1][0]) + preset[1][0]);
	} else if (firstChar == 'G' && number >= 0 && number <= 100) { // Move head rotation
		autoMode = false;
		queue.clear();
		setpos[0] = int(number * 0.01 * (preset[0][1] - preset[0][0]) + preset[0][0]);
	} else if (firstChar == 'E' && number >= 0 && number <= 100) { // Move eye left
		autoMode = false;
		queue.clear();
		setpos[4] = int(number * 0.01 * (preset[4][1] - preset[4][0]) + preset[4][0]);
	} else if (firstChar == 'U' && number >= 0 && number <= 100) { // Move eye right
		autoMode = false;
		queue.clear();
		setpos[3] = int(number * 0.01 * (preset[3][1] - preset[3][0]) + preset[3][0]);
	}
	

	// Manual Movements with WASD
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --
	else if (firstChar == 'w') {		// Forward movement
		fwState = FW_IDLE; bwState = BW_IDLE;
		moveValue = pwmspeed;
		turnValue = 0;
		setpos[0] = (preset[0][1] + preset[0][0]) / 2;
	}
	else if (firstChar == 'q') {		// Stop movement
		fwState = FW_IDLE; bwState = BW_IDLE;
		moveValue = 0;
		turnValue = 0;
		setpos[0] = (preset[0][1] + preset[0][0]) / 2;
	}
	else if (firstChar == 's') {		// Backward movement
		fwState = FW_IDLE; bwState = BW_IDLE;
		moveValue = -pwmspeed;
		turnValue = 0;
		setpos[0] = (preset[0][1] + preset[0][0]) / 2;
	}
	else if (firstChar == 'a') {		// Drive & look left
		fwState = FW_IDLE; bwState = BW_IDLE;
		moveValue = 0;
		turnValue = -pwmspeed;
		setpos[0] = preset[0][0];
	}
	else if (firstChar == 'd') {   		// Drive & look right
		fwState = FW_IDLE; bwState = BW_IDLE;
		moveValue = 0;
		turnValue = pwmspeed;
		setpos[0] = preset[0][1];
	}


	// Manual Eye Movements
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --
	else if (firstChar == 'j') {		// Left head tilt
		setpos[4] = preset[4][0];
		setpos[3] = preset[3][1];
	}
	else if (firstChar == 'l') {		// Right head tilt
		setpos[4] = preset[4][1];
		setpos[3] = preset[3][0];
	}
	else if (firstChar == 'i') {		// Sad head
		setpos[4] = preset[4][0];
		setpos[3] = preset[3][0];
	}
	else if (firstChar == 'k') {		// Neutral head
		setpos[4] = int(0.4 * (preset[4][1] - preset[4][0]) + preset[4][0]);
		setpos[3] = int(0.4 * (preset[3][1] - preset[3][0]) + preset[3][0]);
	}


	// Head movement
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --
	else if (firstChar == 'f') {		// Head up
		setpos[1] = preset[1][0];
		setpos[2] = (preset[2][1] + preset[2][0])/2;
	}
	else if (firstChar == 'g') {		// Head forward
		setpos[1] = preset[1][1];
		setpos[2] = preset[2][0];
	}
	else if (firstChar == 'h') {		// Head down
		setpos[1] = preset[1][0];
		setpos[2] = preset[2][0];
	}
	

	// Arm Movements
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --
	else if (firstChar == 'b') {		// Left arm low, right arm high
		setpos[5] = preset[5][0];
		setpos[6] = preset[6][1];
	}
	else if (firstChar == 'n') {		// Both arms neutral
		setpos[5] = (preset[5][0] + preset[5][1]) / 2;
		setpos[6] = (preset[6][0] + preset[6][1]) / 2;
	}
	else if (firstChar == 'm') {		// Left arm high, right arm low
		setpos[5] = preset[5][1];
		setpos[6] = preset[6][0];
	}
}



// -------------------------------------------------------------------
/// Sequence and generate animations
// -------------------------------------------------------------------

void manageAnimations() {

	// If we are running an animation
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --
	if ((queue.size() > 0) && (animeTimer <= millis())) {
		// Set the next waypoint time
		animation_t newValues = queue.pop();
		animeTimer = millis() + newValues.timer;

		// Set all the joint positions
		for (int i = 0; i < NUMBER_OF_SERVOS; i++) {
			// Scale the positions using the servo calibration values
			setpos[i] = int(newValues.servos[i] * 0.01 * (preset[i][1] - preset[i][0]) + preset[i][0]);
		}


	// If we are in autonomous mode and no movements are queued, generate random movements
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --
	} else if (autoMode && queue.empty() && (animeTimer <= millis())) {

		// For each of the servos
		for (int i = 0; i < NUMBER_OF_SERVOS; i++) {

			// Randomly determine whether or not to update the servo
			if (random(2) == 1) {

				// For most of the servo motors
				if (i == 0 || i == 1 || i == 5 || i == 6) {

					// Randomly determine the new position
					unsigned int min = preset[i][0];
					unsigned int max = preset[i][1];
					if (min > max) {
						min = max;
						max = preset[i][0];
					}
					
					setpos[i] = random(min, max+1);

				// Since the eyes should work together, only look at one of them
				} else if (i == 3) {

					int midPos1 = int((preset[i][1] - preset[i][0])*0.4 + preset[i][0]);
					int midPos2 = int((preset[i+1][1] - preset[i+1][0])*0.4 + preset[i+1][0]);

					// Determine which type of eye movement to do
					// Both eye move downwards
					if (random(2) == 1) {
						setpos[i] = random(midPos1, preset[i][0]);
						float multiplier = (setpos[i] - midPos1) / float(preset[i][0] - midPos1);
						setpos[i+1] = ((1 - multiplier) * (midPos2 - preset[i+1][0])) + preset[i+1][0];

					// Both eyes move in opposite directions
					} else {
						setpos[i] = random(midPos1, preset[i][0]);
						float multiplier = (setpos[i] - preset[i][1]) / float(preset[i][0] - preset[i][1]);
						setpos[i+1] = (multiplier * (preset[i+1][1] - preset[i+1][0])) + preset[i+1][0];
					}
				}

			}
		}

		// Finally, figure out the amount of time until the next movement should be done
		animeTimer = millis() + random(500, 3000);

	}
}



// -------------------------------------------------------------------
/// Manage the movement of the servo motors
///
/// @param  dt  Time in milliseconds since function was last called
///
/// This function uses the formulae:
///   (s = position, v = velocity, a = acceleration, t = time)
///   s = v^2 / (2*a)  <- to figure out whether to start slowing down
///   v = v + a*t      <- to calculate new servo velocity
///   s = s + v*t      <- to calculate new servo position
// -------------------------------------------------------------------

void manageServos(float dt) {

	bool moving = false;

	// For each of the servo motors
	for (int i = 0; i < NUMBER_OF_SERVOS; i++) {

		float posError = setpos[i] - curpos[i];

		// If position error is above the threshold
		if (abs(posError) > CONTROLLER_THRESHOLD && (setpos[i] != -1)) {

			digitalWrite(SERVO_ENABLE_PIN, LOW);
			moving = true;

			// Determine motion direction
			bool dir = true;
			if (posError < 0) dir = false;

			// Determine whether to accelerate or decelerate
			float acceleration = accell[i];
			if ((curvel[i] * curvel[i] / (2 * accell[i])) > abs(posError)) acceleration = -accell[i];

			// Update the current velocity
			if (dir) curvel[i] += acceleration * dt / 1000.0;
			else curvel[i] -= acceleration * dt / 1000.0;

			// Limit Velocity
			if (curvel[i] > maxvel[i]) curvel[i] = maxvel[i];
			if (curvel[i] < -maxvel[i]) curvel[i] = -maxvel[i];
			
			float dP = curvel[i] * dt / 1000.0;

			if (abs(dP) < abs(posError)) curpos[i] += dP;
			else curpos[i] = setpos[i];

			pwm.setPWM(i, 0, curpos[i]);

		} else {
			curvel[i] = 0;
		}
	}

	// Disable servos if robot is not moving
	// This helps prevents the motors from overheating
	if (moving) motorTimer = millis();
	else if (millis() - motorTimer >= SERVO_OFF_TIME) {
		//digitalWrite(SERVO_ENABLE_PIN, HIGH);
		for (int i = 0; i < NUMBER_OF_SERVOS; i++) {
			pwm.setPin(i, 0);
		}
	}
}



// -------------------------------------------------------------------
/// Servo "Soft Start" function
/// 
/// This function tries to start the servos up servo gently,
/// reducing the sudden jerking motion which usually occurs
/// when the motors power up for the first time.
///
/// @param  targetPos  The target position of the servos after startup
/// @param  timeMs     Time in milliseconds in which soft start should complete
// -------------------------------------------------------------------

void softStart(animation_t targetPos, int timeMs) {

	for (int i = 0; i < NUMBER_OF_SERVOS; i++) {
		if (targetPos.servos[i] >= 0) {
			curpos[i] = int(targetPos.servos[i] * 0.01 * (preset[i][1] - preset[i][0]) + preset[i][0]);

			unsigned long endTime = millis() + timeMs / NUMBER_OF_SERVOS;

			while (millis() < endTime) {
				pwm.setPWM(i, 0, curpos[i]);
				delay(10);
				pwm.setPin(i, 0);
				delay(50);
			}
			pwm.setPWM(i, 0, curpos[i]);
			setpos[i] = curpos[i];
		}
	}
}



// -------------------------------------------------------------------
/// Manage the movement of the main motors
///
/// @param  dt  Time in milliseconds since function was last called
// -------------------------------------------------------------------

void manageMotors(float dt) {

	// Update Main Motor Values
	setpos[NUMBER_OF_SERVOS] = moveValue - turnValue;
	setpos[NUMBER_OF_SERVOS + 1] = moveValue + turnValue;

	// Apply turn offset (motor trim) only when motors are active
	if (setpos[NUMBER_OF_SERVOS] != 0) setpos[NUMBER_OF_SERVOS] -= turnOffset;
	if (setpos[NUMBER_OF_SERVOS + 1] != 0) setpos[NUMBER_OF_SERVOS + 1] += turnOffset;

	for (int i = NUMBER_OF_SERVOS; i < NUMBER_OF_SERVOS + 2; i++) {

		float velError = setpos[i] - curvel[i];

		// If velocity error is above the threshold
		if (abs(velError) > CONTROLLER_THRESHOLD && (setpos[i] != -1)) {

			// Determine whether to accelerate or decelerate
			float acceleration = accell[i];
			if (setpos[i] < curvel[i] && curvel[i] >= 0) acceleration = -accell[i];
			else if (setpos[i] < curvel[i] && curvel[i] < 0) acceleration = -accell[i]; 
			else if (setpos[i] > curvel[i] && curvel[i] < 0) acceleration = accell[i];

			// Update the current velocity
			float dV = acceleration * dt / 1000.0;
			if (abs(dV) < abs(velError)) curvel[i] += dV;
			else curvel[i] = setpos[i];
		} else {
			curvel[i] = setpos[i];
		}

		// Apply deadzone offset
		if (curvel[i] > 0) curvel[i] += motorDeadzone;
		else if (curvel[i] < 0) curvel[i] -= motorDeadzone; 

		// Limit Velocity
		if (curvel[i] > maxvel[i]) curvel[i] = maxvel[i];
		if (curvel[i] < -maxvel[i]) curvel[i] = -maxvel[i];
	}

	// Update motor speeds
	motorL.setSpeed(curvel[NUMBER_OF_SERVOS]);
	motorR.setSpeed(curvel[NUMBER_OF_SERVOS+1]);
}



// -------------------------------------------------------------------



// -------------------------------------------------------------------
/// Forward sequence — triggered by sending "Y" (no number)
/// Gradual acceleration: Y50(100ms) → Y100(500ms) → cruise(2s) → stop
// -------------------------------------------------------------------

void startForwardSequence() {
	fwState = FW_ACCEL;
	bwState = BW_IDLE; turnState = TURN_IDLE;  // cancel other sequences
	fwTimer = millis();
	moveValue = int(50 * 2.55);  // Y50 — 起步加速
}

void updateForwardSequence() {
	if (fwState == FW_IDLE) return;

	switch (fwState) {
		case FW_ACCEL:
			if (millis() - fwTimer >= 300) {
				moveValue = int(100 * 2.55);  // Y100 — 全速
				fwTimer = millis();
				fwState = FW_CRUISE;
			}
			break;
		case FW_CRUISE:
			if (millis() - fwTimer >= 2500) {  // 500ms + 2000ms
				moveValue = 0;  // Y0 — 停止
				fwState = FW_IDLE;
			}
			break;
	}
}


// -------------------------------------------------------------------
/// Backward sequence — triggered by sending "M" (no number)
/// Gradual reverse: Y-50(100ms) → Y-100(500ms) → cruise(2s) → stop
// -------------------------------------------------------------------

void startBackwardSequence() {
	bwState = BW_ACCEL;
	fwState = FW_IDLE; turnState = TURN_IDLE;  // cancel other sequences
	bwTimer = millis();
	moveValue = int(-50 * 2.55);  // Y-50 — 起步后退
}

void updateBackwardSequence() {
	if (bwState == BW_IDLE) return;

	switch (bwState) {
		case BW_ACCEL:
			if (millis() - bwTimer >= 300) {
				moveValue = int(-100 * 2.55);  // Y-100 — 全速后退
				bwTimer = millis();
				bwState = BW_CRUISE;
			}
			break;
		case BW_CRUISE:
			if (millis() - bwTimer >= 2500) {  // 500ms + 2000ms
				moveValue = 0;  // Y0 — 停止
				bwState = BW_IDLE;
			}
			break;
	}
}

// -------------------------------------------------------------------
/// Turn sequence — triggered by "J" (left) or "K" (right)
/// X-100/X100 hold 1.5s → X0 (center)
// -------------------------------------------------------------------

void startTurnSequence(bool dir) {
	fwState = FW_IDLE;       // cancel forward
	bwState = BW_IDLE;       // cancel backward
	turnState = TURN_ACTIVE;
	turnDir = dir;
	turnTimer = millis();
	if (dir == 0) turnValue = int(-100 * 2.55);  // X-100 — 左转
	else          turnValue = int( 100 * 2.55);  // X100  — 右转
}

void updateTurnSequence() {
	if (turnState == TURN_IDLE) return;

	if (millis() - turnTimer >= 1500) {  // 1.5 秒
		turnValue = 0;  // X0 — 回正
		turnState = TURN_IDLE;
	}
}

// -------------------------------------------------------------------
/// Salute pose — triggered by "P"
/// T50 (头前倾) + R90 (右臂抬) + L5 (左臂放) + G10 (头右转)
// -------------------------------------------------------------------

void startSalute() {
	fwState = FW_IDLE; bwState = BW_IDLE; turnState = TURN_IDLE;  // cancel other sequences
	autoMode = false;
	queue.clear();
	saluteState = SALUTE_T50;
	saluteTimer = millis();
	// T50 — 头前倾 (neck top)
	setpos[1] = int(50 * 0.01 * (preset[1][1] - preset[1][0]) + preset[1][0]);
}

void updateSalute() {
	if (saluteState == SALUTE_IDLE) return;

	switch (saluteState) {
		case SALUTE_T50:
			if (millis() - saluteTimer >= 100) {
				setpos[6] = int(90 * 0.01 * (preset[6][1] - preset[6][0]) + preset[6][0]);  // R90
				saluteTimer = millis();
				saluteState = SALUTE_R90;
			}
			break;
		case SALUTE_R90:
			if (millis() - saluteTimer >= 300) {
				setpos[5] = int(5 * 0.01 * (preset[5][1] - preset[5][0]) + preset[5][0]);  // L5
				saluteTimer = millis();
				saluteState = SALUTE_L5;
			}
			break;
		case SALUTE_L5:
			if (millis() - saluteTimer >= 300) {
				setpos[0] = int(10 * 0.01 * (preset[0][1] - preset[0][0]) + preset[0][0]);  // G10
				saluteState = SALUTE_IDLE;
			}
			break;
	}
}

// -------------------------------------------------------------------
/// Nod sequence — triggered by "N", loops 10x
/// T10 (抬头) ⇄ T70 (低头) 交替 2 次
// -------------------------------------------------------------------

void startNod() {
	fwState = FW_IDLE; bwState = BW_IDLE; turnState = TURN_IDLE; saluteState = SALUTE_IDLE;
	autoMode = false;
	queue.clear();
	nodState = NOD_UP;
	nodCount = 0;
	nodTimer = millis();
	setpos[1] = int(10 * 0.01 * (preset[1][1] - preset[1][0]) + preset[1][0]);  // T10
}

void updateNod() {
	if (nodState == NOD_IDLE) return;

	switch (nodState) {
		case NOD_UP:
			if (millis() - nodTimer >= 100) {
				setpos[1] = int(70 * 0.01 * (preset[1][1] - preset[1][0]) + preset[1][0]);  // T70
				nodTimer = millis();
				nodState = NOD_DOWN;
			}
			break;
		case NOD_DOWN:
			if (millis() - nodTimer >= 100) {
				nodCount++;
				if (nodCount >= 10) {
					nodState = NOD_IDLE;  // done
				} else {
					setpos[1] = int(10 * 0.01 * (preset[1][1] - preset[1][0]) + preset[1][0]);  // T10
					nodTimer = millis();
					nodState = NOD_UP;
				}
			}
			break;
	}
}

// -------------------------------------------------------------------
/// Shake sequence — triggered by "H", loops 10x
/// G10 (头左转) ⇄ G90 (头右转) 交替 2 次
// -------------------------------------------------------------------

void startShake() {
	fwState = FW_IDLE; bwState = BW_IDLE; turnState = TURN_IDLE;
	saluteState = SALUTE_IDLE; nodState = NOD_IDLE;
	autoMode = false;
	queue.clear();
	shakeState = SHAKE_LEFT;
	shakeCount = 0;
	shakeTimer = millis();
	setpos[0] = int(10 * 0.01 * (preset[0][1] - preset[0][0]) + preset[0][0]);  // G10
}

void updateShake() {
	if (shakeState == SHAKE_IDLE) return;

	switch (shakeState) {
		case SHAKE_LEFT:
			if (millis() - shakeTimer >= 100) {
				setpos[0] = int(90 * 0.01 * (preset[0][1] - preset[0][0]) + preset[0][0]);  // G90
				shakeTimer = millis();
				shakeState = SHAKE_RIGHT;
			}
			break;
		case SHAKE_RIGHT:
			if (millis() - shakeTimer >= 100) {
				shakeCount++;
				if (shakeCount >= 10) {
					shakeState = SHAKE_IDLE; chainState = CHAIN_PAUSE; chainTimer = millis(); 
				} else {
					setpos[0] = int(10 * 0.01 * (preset[0][1] - preset[0][0]) + preset[0][0]);  // G10
					shakeTimer = millis();
					shakeState = SHAKE_LEFT;
				}
			}
			break;
	}
}

// -------------------------------------------------------------------
/// H chain — after shake: j → l → k → i eye sequence
// -------------------------------------------------------------------


void updateChain() {
	if (chainState == CHAIN_IDLE) return;

	switch (chainState) {
		case CHAIN_PAUSE:
			if (millis() - chainTimer >= 300) {
				setpos[4] = preset[4][0]; setpos[3] = preset[3][1];  // j: 左眼斜
				chainTimer = millis();
				chainState = CHAIN_J;
			}
			break;
		case CHAIN_J:
			if (millis() - chainTimer >= 400) {
				setpos[4] = preset[4][1]; setpos[3] = preset[3][0];  // l: 右眼斜
				chainTimer = millis();
				chainState = CHAIN_L;
			}
			break;
		case CHAIN_L:
			if (millis() - chainTimer >= 400) {
				setpos[4] = int(0.4*(preset[4][1]-preset[4][0])+preset[4][0]);  // k: 回中
				setpos[3] = int(0.4*(preset[3][1]-preset[3][0])+preset[3][0]);
				chainTimer = millis();
				chainState = CHAIN_K;
			}
			break;
		case CHAIN_K:
			if (millis() - chainTimer >= 400) {
				setpos[4] = preset[4][0]; setpos[3] = preset[3][0];  // i: 悲伤眼
				chainState = CHAIN_IDLE;
			}
			break;
	}
}

// -------------------------------------------------------------------
/// Dance sequence — triggered by "D", loops 5x
/// L80→R80→G80→X100→L10→R10→G20→X-100
// -------------------------------------------------------------------

void startDance() {
	fwState = FW_IDLE; bwState = BW_IDLE; turnState = TURN_IDLE;
	saluteState = SALUTE_IDLE; nodState = NOD_IDLE; shakeState = SHAKE_IDLE; chainState = CHAIN_IDLE;
	autoMode = false;
	queue.clear();
	danceState = DANCE_L80;
	danceCycle = 0;
	danceTimer = millis();
	setpos[5] = int(80 * 0.01 * (preset[5][1] - preset[5][0]) + preset[5][0]);  // L80
}

void updateDance() {
	if (danceState == DANCE_IDLE) return;

	if (millis() - danceTimer < danceStepDelay()) return;

	switch (danceState) {
		case DANCE_L80:
			setpos[6] = int(80 * 0.01 * (preset[6][1] - preset[6][0]) + preset[6][0]);  // R80
			danceState = DANCE_R80; break;
		case DANCE_R80:
			setpos[0] = int(80 * 0.01 * (preset[0][1] - preset[0][0]) + preset[0][0]);  // G80
			danceState = DANCE_G80; break;
		case DANCE_G80:
			turnValue = int(100 * 2.55);  // X100
			danceState = DANCE_X100; break;
		case DANCE_X100:
			setpos[5] = int(10 * 0.01 * (preset[5][1] - preset[5][0]) + preset[5][0]);  // L10
			danceState = DANCE_L10; break;
		case DANCE_L10:
			setpos[6] = int(10 * 0.01 * (preset[6][1] - preset[6][0]) + preset[6][0]);  // R10
			danceState = DANCE_R10; break;
		case DANCE_R10:
			setpos[0] = int(20 * 0.01 * (preset[0][1] - preset[0][0]) + preset[0][0]);  // G20
			danceState = DANCE_G20; break;
		case DANCE_G20:
			turnValue = int(-100 * 2.55);  // X-100
			danceState = DANCE_XM100; break;
		case DANCE_XM100:
			danceCycle++;
			if (danceCycle >= 5) {
				moveValue = 0; setpos[0] = (preset[0][1] + preset[0][0]) / 2;  // q: 停止动作
				turnValue = 0;
				danceState = DANCE_IDLE;
			} else {
				setpos[5] = int(80 * 0.01 * (preset[5][1] - preset[5][0]) + preset[5][0]);  // L80
				danceState = DANCE_L80;
			}
			break;
	}
	danceTimer = millis();
}

uint16_t danceStepDelay() {
	switch (danceState) {
		case DANCE_L80:   return 500;
		case DANCE_R80:   return 500;
		case DANCE_G80:   return 300;
		case DANCE_X100:  return 300;
		case DANCE_L10:   return 500;
		case DANCE_R10:   return 500;
		case DANCE_G20:   return 300;
		case DANCE_XM100: return 300;
		default: return 0;
	}
}

// -------------------------------------------------------------------

// -------------------------------------------------------------------
/// Main program loop
// -------------------------------------------------------------------

void loop() {

	// Read any new serial messages
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --

 
	if (Serial.available() > 0 || mySerial.available() > 0){
		readSerial();
	}

		// Update forward sequence state machine
		updateForwardSequence();
		updateBackwardSequence();
		updateTurnSequence();
		updateSalute();
		updateNod();
		updateShake();
		updateChain();
		updateDance();

		// Load or generate new animations
		// -- -- -- -- -- -- -- -- -- -- -- -- -- --
		manageAnimations();


	// Move Servos and wheels at regular time intervals
	// -- -- -- -- -- -- -- -- -- -- -- -- -- --
	if (millis() - updateTimer >= SERVO_UPDATE_TIME) {
		updateTimer = millis();

		unsigned long newTime = micros();
		float dt = (newTime - lastTime) / 1000.0;
		lastTime = newTime;

		manageServos(dt);
		manageMotors(dt);
	}


}
