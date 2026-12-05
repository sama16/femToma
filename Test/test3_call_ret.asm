# Test 3: CALL / RET, plus all ALU ops and a taken BEQ that skips code
# Data: M[0]=5, M[1]=9
# Expected: M[2] = 45 (5*9), M[3] = NOR(45,0) = -46, R6 = 40
        LOAD  R2, 0(R0)       # R2 = 5
        LOAD  R3, 1(R0)       # R3 = 9
        CALL  mulfn           # R1 = return address, jump to mulfn
        STORE R4, 2(R0)       # M[2] = R4
        NOR   R5, R4, R0      # R5 = ~R4
        STORE R5, 3(R0)       # M[3] = R5
        BEQ   R0, R0, end     # always taken: skips the function body
mulfn:  MUL   R4, R2, R3      # R4 = 45
        SUB   R6, R4, R2      # R6 = 40
        ADD   R7, R6, R0      # R7 = 40
        RET                   # back to the STORE after CALL
end:
