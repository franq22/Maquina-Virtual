mov EDX, 0
add EDX, 4 
mov [EDX+4], 0
xor [EDX+4], 7
sys 1
mov EAX, [EDX+4]
swap AX, AL
div AX, 1
