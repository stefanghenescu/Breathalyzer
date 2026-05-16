#include <Arduino.h>
#include <LiquidCrystal_I2C.h>
#include <Wire.h>

#define GAS_SENSOR A0
#define LED_GREEN 7
#define LED_RED 6
#define BUTTON 2
#define BUZZER 5
#define MIC 3

#define BLOW_SECONDS 5
#define LEGAL_THRESHOLD_MGL 0.2
#define MAX_MGL 2.5
#define CLICK_WINDOW_MS 500

LiquidCrystal_I2C lcd(0x27, 16, 2);

float cleanAirADC = 560.0;
float alcoholScaleFactor = 0.35;  // recalculat la calibrare cu spirt
bool baselineSet = false;

// power-law inspirata din curba RS/R0 din datasheet MQ-3
float toMgL(float adcVal) {
	float ratio = adcVal / cleanAirADC;

	if (ratio <= 1.0) {
		return 0.0;
	}

	float mgL = alcoholScaleFactor * pow(ratio - 1.0, 1.6);

	if (mgL < 0) {
		mgL = 0;
	}

	if (mgL > MAX_MGL) {
		mgL = MAX_MGL;
	}

	return mgL;
}

void beep(int ms) {
	digitalWrite(BUZZER, HIGH);
	delay(ms);
	digitalWrite(BUZZER, LOW);
}

void showIdle() {
	lcd.clear();
	lcd.setCursor(0, 0);
	lcd.print("   Etilotest    ");
	lcd.setCursor(0, 1);
	lcd.print(" Apasa butonul  ");
}

void waitForButtonPress() {
	while (digitalRead(BUTTON) == LOW) {
		delay(10);
	}

	while (digitalRead(BUTTON) == HIGH) {
		delay(10);
	}

	delay(50);

	while (digitalRead(BUTTON) == LOW) {
		delay(10);
	}
}

// numar click-urile rapide intr-o fereastra de timp
// 3 click-uri = calibrare baseline, 4 click-uri = calibrare alcool
int countClicks() {
	int clicks = 1;
	unsigned long windowStart = millis();

	while (millis() - windowStart < CLICK_WINDOW_MS) {
		if (digitalRead(BUTTON) == LOW) {
			delay(50);
			if (digitalRead(BUTTON) == LOW) {
				clicks++;

				while (digitalRead(BUTTON) == LOW) {
					delay(10);
				}

				windowStart = millis();
			}
		}
	}

	return clicks;
}

void countdown(int seconds) {
	for (int i = seconds; i > 0; i--) {
		lcd.setCursor(0, 1);
		lcd.print("  Astept: ");
		lcd.print(i);
		lcd.print("s     ");
		delay(1000);
	}
}

// fac media a 100 de citiri pentru a reduce zgomotul
float readSensorAverage() {
	float sum = 0;
	for (int i = 0; i < 100; i++) {
		sum += analogRead(GAS_SENSOR);
		delay(10);
	}
	return sum / 100.0;
}

void calibrateBaseline() {
	lcd.clear();
	lcd.setCursor(0, 0);
	lcd.print(" Etapa 1/2      ");
	lcd.setCursor(0, 1);
	lcd.print("  Aer curat!    ");
	beep(100);

	countdown(5);

	cleanAirADC = readSensorAverage();
	baselineSet = true;

	beep(200);

	lcd.clear();
	lcd.setCursor(0, 0);
	lcd.print(" Baseline OK!   ");
	lcd.setCursor(0, 1);
	lcd.print("Base=");
	lcd.print((int)cleanAirADC);
	delay(2000);

	showIdle();
}

void calibrateAlcohol() {
	lcd.clear();
	lcd.setCursor(0, 0);
	lcd.print(" Etapa 2/2      ");
	lcd.setCursor(0, 1);
	lcd.print(" Pune spirt!    ");
	delay(1500);

	lcd.clear();
	lcd.setCursor(0, 0);
	lcd.print(" Apasa cand     ");
	lcd.setCursor(0, 1);
	lcd.print(" spirt e gata!  ");
	waitForButtonPress();
	beep(100);

	lcd.clear();
	lcd.setCursor(0, 0);
	lcd.print(" Masoara...     ");
	countdown(5);

	float alcoholADC = readSensorAverage();

	if (alcoholADC <= cleanAirADC + 10) {
		lcd.clear();
		lcd.setCursor(0, 0);
		lcd.print(" Eroare!        ");
		lcd.setCursor(0, 1);
		lcd.print(" Spirt prea mic ");
		beep(1000);
		delay(2000);
		showIdle();
		return;
	}

	// calculez coeficientul de scalare astfel incat spirt pur = 1.5 mg/L
	float ratio = alcoholADC / cleanAirADC;
	alcoholScaleFactor = 1.5 / pow(ratio - 1.0, 1.6);

	beep(500);

	lcd.clear();
	lcd.setCursor(0, 0);
	lcd.print(" Alcool OK!     ");
	lcd.setCursor(0, 1);
	lcd.print("Spirt=");
	lcd.print((int)alcoholADC);
	delay(2000);

	showIdle();
}

void setup() {
	pinMode(LED_GREEN, OUTPUT);
	pinMode(LED_RED, OUTPUT);
	pinMode(BUZZER, OUTPUT);
	pinMode(BUTTON, INPUT_PULLUP);
	pinMode(MIC, INPUT);

	digitalWrite(LED_GREEN, LOW);
	digitalWrite(LED_RED, LOW);
	digitalWrite(BUZZER, LOW);

	Wire.begin();
	lcd.init();
	lcd.backlight();

	showIdle();
}

void loop() {
	if (digitalRead(BUTTON) == LOW) {
		delay(50);	// debounce initial

		if (digitalRead(BUTTON) == HIGH) {
			return;
		}

		while (digitalRead(BUTTON) == LOW) {
			delay(10);
		}

		int clicks = countClicks();

		if (clicks == 3) {
			calibrateBaseline();
			return;
		}

		if (clicks == 4) {
			calibrateAlcohol();
			return;
		}

		// 1 sau 2 click-uri, test normal
		lcd.clear();
		lcd.setCursor(0, 0);
		lcd.print(" Pregateste-te! ");
		delay(2000);

		lcd.clear();
		lcd.setCursor(0, 0);
		lcd.print("     SUFLA!     ");
		beep(200);

		int peak = 0;

		for (int s = BLOW_SECONDS; s > 0; s--) {
			bool blowing = false;

			// citesc senzorul de 10 ori pe secunda si retin maximul
			for (int i = 0; i < 10; i++) {
				int val = analogRead(GAS_SENSOR);

				if (val > peak) {
					peak = val;
				}

				if (digitalRead(MIC) == HIGH) {
					blowing = true;
				}

				delay(100);
			}

			if (!blowing) {
				lcd.setCursor(0, 1);
				lcd.print("  Sufla mai tare");
				delay(2000);

				// verific inca 2 secunde daca utilizatorul incepe sa sufle
				bool blowingNow = false;
				for (int i = 0; i < 20; i++) {
					if (digitalRead(MIC) == HIGH) {
						blowingNow = true;
					}

					delay(100);
				}

				if (!blowingNow) {
					beep(300);
					lcd.clear();
					lcd.setCursor(0, 0);
					lcd.print("  Test anulat!  ");
					lcd.setCursor(0, 1);
					lcd.print("                ");
					delay(3000);
					showIdle();
					return;
				}
			} else {
				lcd.setCursor(0, 1);
				lcd.print("                ");
			}
		}

		lcd.clear();
		lcd.setCursor(0, 0);
		lcd.print("      STOP!     ");
		beep(500);
		delay(1000);

		float alc = toMgL(peak);

		lcd.clear();
		lcd.setCursor(0, 0);
		if (alc < LEGAL_THRESHOLD_MGL) {
			lcd.print("  Rezultat: OK  ");
			digitalWrite(LED_GREEN, HIGH);
			digitalWrite(LED_RED, LOW);
		} else {
			lcd.print(" ATENTIE: ALCOOL");
			digitalWrite(LED_GREEN, LOW);
			digitalWrite(LED_RED, HIGH);
			beep(1000);
		}

		lcd.setCursor(0, 1);
		lcd.print("Val:");
		lcd.print(alc, 2);
		lcd.print("mg/L");

		delay(5000);

		digitalWrite(LED_GREEN, LOW);
		digitalWrite(LED_RED, LOW);
		showIdle();
	}
}