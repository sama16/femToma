# Test 2: loop - sum of an array (LOAD, ADD, SUB, BEQ, STORE)
# Data: M[0]=1 (constant), M[1]=N, M[2]=array base, array at 10..14
# Expected: M[3] = 10+20+30+40+50 = 150
        LOAD  R4, 0(R0)       # R4 = 1
        LOAD  R2, 1(R0)       # R2 = N (counter)
        LOAD  R1, 2(R0)       # R1 = &array
loop:   BEQ   R2, R0, done    # exit when counter == 0 (taken once -> 1 mispredict)
        LOAD  R5, 0(R1)       # R5 = array[i]
        ADD   R3, R3, R5      # sum += array[i]
        ADD   R1, R1, R4      # pointer++
        SUB   R2, R2, R4      # counter--
        BEQ   R0, R0, loop    # unconditional jump back (taken -> mispredicted)
done:   STORE R3, 3(R0)       # M[3] = sum
