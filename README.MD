# Pico Keyboard

A simple keyboard firmware (still a prototype)

## Concept
1. Read from the built-in keyboard FPC cable
2. Process the keystrokes
3. Send the keystroke via USB
4. Send any needed keypress back to motherboard (future)

## Prototype version
From V1 to V3, I was rushed to make it finish as I need to bring the laptop to class. I disregarded most of prototyping board tips (no test point, SMD everything) as I want to make it finish as soon as possible but that took turn on the cost and quality.
- ### V1 (Fail)
    <img src="res/pcb.png" width="240"></img>

    - #### Material
        - 30 pin 0.8mm pitch FPC connector
        - Regular pi pico
    - #### Failure point
        - Rushed
        - Disregard of the pin layout
        - Lack test point
        - Can't take advantage of the PIO
- ### V2 (In Use)
    <img src="res/pcb2.png" width="240">


    - #### Material
        - 30 pin 0.8mm pitch FPC connector
        - rp2040 zero
        - 74HC4067 Multiplexer
    - #### Failure point
        - Rushed
        - Poor PIO interupt coding
        - Slow key capture
        - Lack test point
        - Exposed and flexing fpc cable as PCB was attached to the lid
- ### V3 (Fail)
    - #### Material
        - 30 pin 0.8mm pitch FPC connector to connect to the keyboard
        - 30 pin 0.8mm pitch FPC connector to connect to the laptop
        - pi pico 2 W
        - 74HC4067 Multiplexer
        - PC817 Optocoupler
        - Lipo battery
    - #### Failure point
        - Rushed as final exam comes
        - Lack test point
        - Can't take advantage of the PIO
        - Doesn't bother to do any testing before making PCB

- ### V4 (coming)
    I decided to take things slow and steady as final exam is over

## Motive

#### The start
> So basically, my DELL Inspiron 15 7559 keyboard just decided to stop working one day. 

> I deduced the problem to the PS/2 driver not re-initializing since the built-in keyboard uses PS/2 to interface with the motherboard

> Interestingly, the backlight toggle still work when any other key won't.

#### The problem
> The keyboard would only work after a restart or a full showdown(fast shutdown disable)

> it will not work after hibernate/sleep, but what's amazing is the trackpad keeps working.

> This narrow the problem to 1 possibility, the keyboard driver IC was cooked and did not re-initialize when waking up from a sleep.

#### The solution
> I want to build a pcb which can read the keyboard directly and send the keystrokes as USB protocol, completely bypassing the broken keyboard driver IC
