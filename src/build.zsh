#! /usr/bin/zsh

set -e

COACH_DEV=/dev/ttyACM0
PLAYER_DEV=/dev/ttyACM1

if [[ $1 == "coach" ]]; then
    arduino-cli compile --fqbn adafruit:avr:feather32u4 --build-property "compiler.cpp.extra_flags=-Icommon" coach
    arduino-cli upload -v -p $COACH_DEV --fqbn adafruit:avr:feather32u4 coach
    arduino-cli monitor -p $COACH_DEV
    shift
fi

if [[ $1 == "player" ]]; then
    arduino-cli compile --fqbn adafruit:avr:feather32u4 --build-property "compiler.cpp.extra_flags=-Icommon" player
    arduino-cli upload -v -p $PLAYER_DEV --fqbn adafruit:avr:feather32u4 player
    arduino-cli monitor -p $PLAYER_DEV
fi
