#!/bin/sh
set -eu

calculator=$1

check() {
    expected=$1
    shift
    actual=$("$calculator" "$@")
    if [ "$actual" != "$expected" ]; then
        echo "Expected $expected for $*, got $actual" >&2
        exit 1
    fi
}

check_error() {
    expected_status=$1
    expected_message=$2
    shift 2
    status=0
    actual=$("$calculator" "$@" 2>&1) || status=$?
    if [ "$status" -ne "$expected_status" ] || [ "$actual" != "$expected_message" ]; then
        echo "Unexpected result for $* (exit $status): $actual" >&2
        exit 1
    fi
}

check 5 2 + 3
check -2 3 - 5
check 18 4.5 '*' 4
check 3.5 7 / 2
check -4 -8 / 2
check -4 8 / -2
check 1 10 % 3
check -1 -10 % 3
check 1 10 % -3
check_error 1 "Division or remainder by zero." 1 / 0
check_error 1 "Division or remainder by zero." 1 / -0
check_error 1 "Division or remainder by zero." 10 % 0
check_error 1 "Division or remainder by zero." 10 % -0
check_error 2 "Both operands must be finite numbers." 1abc + 2
check_error 2 "Both operands must be finite numbers." inf + 2
check_error 2 "Unknown operator. Use +, -, *, /, or %." 1 '^' 2
echo "Calculator tests passed."
