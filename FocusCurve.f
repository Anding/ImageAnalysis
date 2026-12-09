\ Numerical focus-curve binding; equipment and acceptance policy belong to callers.

\ ( width height -- status ) Reset the run with fixed bitmap geometry.
\ Every valid stellar curve contributes to the centre-weighted final estimate.
Extern: int "C" start_computation( int width, int height ) ;
\ ( stars exposure-addr -- status ) Freeze identities and their spatial weights;
\ recommend the run's exposure baseline independently of final curve weighting.
Extern: int "C" select_focus_stars( int * stars, int * exposure ) ;
\ ( stars position exposure-addr -- status ) Retain best trial; recommend local exposure.
Extern: int "C" add_focus_point(
    int * stars, int focus_position, int * exposure
) ;
\ ( -- status ) Commit the best available trial at this focus position.
Extern: int "C" finish_focus_point( ) ;
\ ( focus-addr error-addr -- status ) Finish the run; outputs are integer steps.
Extern: int "C" finish_computation( int * best_focus, int * error ) ;
