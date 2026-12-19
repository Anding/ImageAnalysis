\ Native tracked-star tilt and backfocus computation. Each family owns separate
\ numerical state and observation files, never equipment or autofocus state.
\ Forth supplies confirmed cumulative screw coordinates and retained-image
\ associations; C consumes the stars synchronously and retains numerical samples.
\ Retakes replace the sample at that coordinate without deleting images/events.
\ Geometry and the fixed physical capture orientation must remain unchanged.
\ native\sensor_metrology.h defines the ABI, fitting rules and schema.
\ Status: 0 success, -1 invalid, -2 lifecycle, -3 I/O, -4 allocation,
\ -5 insufficient fitted coverage/bracketing (get-result only).

\ Start an independent tilt run in an existing UUID directory. Width/height are
\ bitmap pixels; neither an active context nor an existing dataset is replaced.
Extern: int "C" start_tilt_computation(
    char * directory, int width, int height
) ;

\ Add a synchronous tilt measurement. Axis is 0 H or 1 V, offsets addresses four
\ signed 32-bit hundredths-of-turn coordinates TL/TR/BL/BR, JSON is NUL-terminated.
\ Uneven partial movements remain observations but do not enter the pure-mode fit.
Extern: int "C" add_tilt_point(
    int * stars, int axis, int * offsets, char * observation_json
) ;

\ Query provisional tilt without consuming state: four double screw turns,
\ eighteen uint32 fitted counts and eighteen double regional best-position
\ medians, H grid then V grid. NaN means unavailable; -5 is not a capture error.
Extern: int "C" get_tilt_result(
    double * turns, int * counts, double * optima
) ;

\ Persist completion and numerical results, then release tilt state. Success
\ means files closed, not that sufficient stars yielded a correction. The JSON
\ completion remains caller-owned; numerical result.valid is stored separately.
Extern: int "C" finish_tilt_computation( char * completion_json ) ;

\ Start separate backfocus state. This does not autofocus or redirect its files.
Extern: int "C" start_backfocus_computation(
    char * directory, int width, int height
) ;

\ Add an independently focused measurement. Axis is 2, offsets addresses B1/B2/B3
\ hundredths of a turn. Only equal confirmed spacing changes enter the fit.
Extern: int "C" add_backfocus_point(
    int * stars, int axis, int * offsets, char * observation_json
) ;

\ Query three equal spacing corrections, nine fitted counts and nine regional
\ best-position medians. Turns are relative to entry zero, positive clockwise.
\ The centre region is reported but excluded from the outer-field objective.
Extern: int "C" get_backfocus_result(
    double * turns, int * counts, double * optima
) ;

\ Store completion/results and release only backfocus. Incomplete optical fits
\ produce result.valid=false/null corrections, not a fabricated best spacing.
Extern: int "C" finish_backfocus_computation( char * completion_json ) ;
