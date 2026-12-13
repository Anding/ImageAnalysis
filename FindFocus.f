\ Coarse focus search uses independent measured sweeps, without curve fitting or
\ star tracking. C ranks each frame by valid star count times the median of
\ roundness/HFD-squared and retains only this sweep's best measured position.
\ Forth owns motion, acquisition, cancellation, stopping policy and FITS storage;
\ these bindings neither operate equipment nor retain caller-owned star lists.

\ ( lower-limit upper-limit increment -- status )
\ Start a fresh sweep, discarding the previous winner. Pass the original search
\ limits on every sweep, not the newly narrowed bounds, and the current positive
\ increment. Coordinates are signed integer focuser steps. Return 0 on success
\ or -1 for reversed limits/nonpositive increment; invalid starts reset the sweep.
Extern: int "C" start_findfocus( int lower_limit, int upper_limit, int increment ) ;

\ ( stars position -- status )
\ Submit a measured position inside the original limits. Stars is the existing
\ headerless, zero-terminated StarRecord list (at most MAX_STARS). Only finite
\ positive HFD and roundness in (0,1] with finite positive contributions count;
\ saturation is not an exclusion. The list is consumed before returning.
\ Return 0 even for a starless/all-invalid frame, which cannot win. Return -1
\ for invalid state, a null list or an out-of-limit position. Ties keep the first.
Extern: int "C" add_findfocus_point( int * stars, int position ) ;

\ ( best-addr start-addr end-addr increment-addr -- status )
\ End this sweep. Return 0 and write four integer cells: the best measured
\ position, next start/end at best +/- floor(old increment/2) clipped to the
\ original limits, and max(1,floor(old increment/5)). Sample both bounds next
\ time, including end when the spacing does not divide the interval.
\ Return -1 without writing outputs if no frame could win or the state/output
\ addresses are invalid. Every finish deactivates the sweep; start the next
\ sweep explicitly, with no retained scores or samples from this one.
Extern: int "C" finish_findfocus(
    int * best, int * start, int * end, int * increment
) ;
