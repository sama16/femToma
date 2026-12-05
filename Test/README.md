# Test programs

| Program | Covers | Expected result |
|---|---|---|
| test1_arith_mem | LOAD, STORE, ADD, SUB, NOR, MUL; RAW, WAR, WAW; load waiting on an older store | M[3]=29, M[4]=-7, R7=6, R4=29 |
| test2_loop | loop with BEQ (always-not-taken mispredictions), array sum | M[3]=150 |
| test3_call_ret | CALL, RET, NOR, MUL, taken BEQ that squashes wrong-path code | M[2]=45, M[3]=-46, R6=40 |

Run all: `cd "Source Code" && make test`
