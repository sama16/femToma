# Test 1: arithmetic, logic and memory (LOAD, STORE, ADD, SUB, NOR, MUL)
# Shows RAW dependences, a long MUL latency, and WAR/WAW hazards removed by renaming.
# Data: M[0]=6, M[1]=7, M[2]=3
        LOAD  R1, 0(R0)       # R1 = 6
        LOAD  R2, 1(R0)       # R2 = 7
        MUL   R3, R1, R2      # R3 = 42   (waits for both loads, 12 cycles)
        ADD   R4, R1, R2      # R4 = 13   (independent of MUL -> runs in parallel)
        SUB   R5, R3, R4      # R5 = 29   (waits for MUL)
        NOR   R6, R1, R0      # R6 = ~6 = -7
        LOAD  R2, 2(R0)       # R2 = 3    (WAW/WAR on R2, removed by renaming)
        ADD   R7, R2, R2      # R7 = 6    (must see the NEW R2)
        STORE R5, 3(R0)       # M[3] = 29
        STORE R6, 4(R0)       # M[4] = -7
        LOAD  R4, 3(R0)       # R4 = 29   (must wait for the store to M[3])
