

#ifndef MOTOR_CONTROLLER_HPP
#define MOTOR_CONTROLLER_HPP

// MOTOR CONTROLLER CLASS
class MotorController {
public:
	// Constructor
	MotorController(uint8_t _dirPin, uint8_t _pwmPin, uint8_t _brkPin, bool _brkEnabled = true);
	
	// Functions
	void setSpeed(int pwmValue);

	// Default destructor
	~MotorController();

private:
	uint8_t dirPin, pwmPin, brkPin;
	bool reverse, brake, brakeEnabled;
};



MotorController::MotorController(uint8_t _dirPin, uint8_t _pwmPin, uint8_t _brkPin, bool _brkEnabled) {
	dirPin = _dirPin;
	pwmPin = _pwmPin;
	brkPin = _brkPin;
	brakeEnabled = _brkEnabled;

	pinMode(dirPin, OUTPUT);     // Motor Direction
	pinMode(brkPin, OUTPUT);     // Motor Brake
	digitalWrite(dirPin, HIGH);

	reverse = false;
	if (brakeEnabled) {
		digitalWrite(brkPin, HIGH);
		brake = true;
	} else {
		digitalWrite(brkPin, LOW);
		brake = false;
	}
}


/**
 * Default Destructor
 */
MotorController::~MotorController() {
	// Empty
}



void MotorController::setSpeed(int pwmValue) {

	// Bound the PWM value to +-255
	if (pwmValue > 255) pwmValue = 255;
	else if (pwmValue < -255) pwmValue = -255;
	
	// Forward direction
	if (pwmValue > 0 && reverse) {
		digitalWrite(dirPin, HIGH);
		reverse = false;

		// Release the brake
		if (brake) {
			digitalWrite(brkPin, LOW);
			brake = false;
		}

	// Reverse direction
	} else if (pwmValue < 0 && !reverse) {
		digitalWrite(dirPin, LOW);
		reverse = true;

		// Release the brake
		if (brake) {
			digitalWrite(brkPin, LOW);
			brake = false;
		}

	// If there is no movement, engage the brake
	} else if (brakeEnabled && !brake) {
		digitalWrite(brkPin, HIGH);
		brake = true;
	}
	
	// Send PWM value
	analogWrite(pwmPin, abs(pwmValue));
}


#endif /* MOTOR_CONTROLLER_HPP */