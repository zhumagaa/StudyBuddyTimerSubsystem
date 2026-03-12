## What the code does

* Controls a 4-digit 7-segment timer display using a keypad and a switch
* Controls a piezo buzzer that acts like an alarm
* Controls a pushbutton that acts like a pressure sensor

* Timer display, keypad, buzzer, switch and pushbutton are initialized
* Runs using tasks

* Timer display shows time in mm.ss format.
* Timer display subsystem waits for time input from user (entered with a keypad) and displays "typed" digits on the screen
* While countdown is not active, timer display allows to delete digits input by user. Code handles errors if invalid time is entered (value for seconds >59 is considered invalid) by displaying dashes and making a sound. After that, user is welcomed to enter time again.
* User can enable countdown by flipping the switch to "enable" position. Otherwise, the timer display will keep displaying time input by user.
* While countdown is active, the alarm subsystem is active. While it is active, if switch is flipped back to "off" position, it will stop the timer until it's flipped back.
* While countdown is active, it will not take input from any of the buttons on keypad, except for "#". If "#" is pressed while countdown is active, timer will fast time forward to 00.00.
* When countdown reaches 00.00, it lets the user know that it's finished with a short sound from a buzzer. After that, the user is welcomed to enter time again.
* Pushbutton and buzzer are a part of an alarm system that is active when countdown is active.
* Buzzer has three instances when it makes a sound: when time entered by user is invalid, when countdown has finished, and while countdown is active and pressure sensor doesn't detect phone in the designated platform.

## Important note
This repository is a subsystem of a project titled "Study Buddy". It is meant to be working side by side with [LCD Subsystem](https://github.com/garciah27/ECE-218-Study-Buddy-LCD-Subsystem-Part).

## Wiring
* Please see attached file for more information on pinout. 

