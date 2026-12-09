\ Executable hardware-free focus-curve example. Three persistent star records
\ describe one central star and two corner stars through a nine-position sweep.
\ The central curve has weight 1; each corner has weight 1/3. All curves fit,
\ but the weighted result is the central minimum, not the unweighted median.
\ This exercises the bitmap-geometry ABI and Forth's ownership of input records.
need ImageAnalysis
need simple-tester

create focus.test.records StarRecord 4 * allot
variable focus.test.exposure
variable focus.test.best
variable focus.test.error
1000000 focus.test.exposure !

: focus.test.hfd ( position centre -- ) ( F: -- diameter )
\ Evaluate the same direct-HFD hyperbola used by the numerical regression:
\ a two-pixel minimum and an asymptotic slope of 0.02 pixels per motor step.
    - s>f 0.02e f* fdup f* 4e f+ fsqrt
;

: focus.test.star { x y centre position record -- }
\ Populate one measurement in caller-owned storage. Exposure risks remain zero,
\ with a neutral scale, so this example tests the fit rather than retry guidance.
    10 record star.positive-pixel-count !
    x s>f record star.x df!
    y s>f record star.y df!
    100000e record star.flux df!
    1e record star.roundness df!
    1e record star.exposure-scale df!
    position centre focus.test.hfd record star.hfd df!
;

: focus.test.populate { position -- }
\ Reuse the list at each position, including its zero terminator. The analyzer
\ copies samples; later writes must not change previously submitted observations.
    focus.test.records StarRecord 4 * erase
    128 128 5000 position focus.test.records focus.test.star
    0 0 5100 position focus.test.records StarRecord + focus.test.star
    256 256 5200 position focus.test.records StarRecord 2* + focus.test.star
;

: focus.test.sweep ( -- status )
\ Submit and commit the nine bracket positions without acquiring any images.
\ Return an unexpected analyzer status directly so simple-tester reports failure.
    9 0 do
        4600 i 100 * + dup focus.test.populate
        focus.test.records swap focus.test.exposure add_focus_point
        ?dup if unloop exit then
        finish_focus_point ?dup if unloop exit then
    loop
    0
;

Tstart
\ Geometry is bitmap width and height, not a requested number of survivors.
T{ 257 257 start_computation }T 0 ==
5000 focus.test.populate
T{ focus.test.records focus.test.exposure select_focus_stars }T 0 ==
T{ focus.test.sweep }T 0 ==
T{ focus.test.best focus.test.error finish_computation }T 0 ==
T{ focus.test.best @ }T 5000 ==
T{ focus.test.error @ }T 1 ==
Tend
