\ Hardware-free coarse-focus ABI example. Reuse caller-owned star storage at
\ three measured positions: a populous, sharp, round frame must beat both a
\ sparse frame and a populous blurred one. The second sweep starts starless
\ to demonstrate that native scores never carry across sweeps.
need ImageAnalysis
need simple-tester

create findfocus.test.stars StarRecord 9 * allot
variable findfocus.test.best
variable findfocus.test.start
variable findfocus.test.end
variable findfocus.test.increment

: findfocus.test.frame { count diameter -- }
\ Populate up to eight identical synthetic stars and leave a zero terminator.
\ Diameter is in bitmap pixels; DF! writes the C ABI's eight-byte doubles.
    findfocus.test.stars StarRecord 9 * erase
    count 0 ?do
        findfocus.test.stars i StarRecord * +
        10 over star.positive-pixel-count !
        diameter s>f dup star.hfd df!
        1e star.roundness df!
    loop
;

: findfocus.test.finish ( -- status )
\ Native finish fills four Forth integer cells without moving any equipment.
    findfocus.test.best findfocus.test.start
    findfocus.test.end findfocus.test.increment finish_findfocus
;

Tstart
T{ 1000 10000 500 start_findfocus }T 0 ==
1 1 findfocus.test.frame
T{ findfocus.test.stars 2000 add_findfocus_point }T 0 ==
8 2 findfocus.test.frame
T{ findfocus.test.stars 3000 add_findfocus_point }T 0 ==
8 4 findfocus.test.frame
T{ findfocus.test.stars 4000 add_findfocus_point }T 0 ==
\ Erase the input before finishing: native processing must already be complete.
0 0 findfocus.test.frame
T{ findfocus.test.finish }T 0 ==
T{ findfocus.test.best @ }T 3000 ==
T{ findfocus.test.start @ }T 2750 ==
T{ findfocus.test.end @ }T 3250 ==
T{ findfocus.test.increment @ }T 100 ==

T{ 1000 10000 100 start_findfocus }T 0 ==
T{ findfocus.test.stars 2750 add_findfocus_point }T 0 ==
T{ findfocus.test.finish }T -1 ==
Tend
