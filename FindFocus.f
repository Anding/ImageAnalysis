\ Coarse focus search uses independent measured sweeps, without curve fitting or
\ star tracking. C ranks each frame by valid star count times the median of
\ weighted roundness/HFD-squared and retains only this sweep's best measured position.
\ Forth owns motion, acquisition, cancellation, stopping policy and FITS storage;
\ these bindings neither operate equipment nor retain caller-owned star lists.

\ ( radius divisor count-weight roundness-weight size-weight -- status )
\ Configure fixed integer settings before the run. Radius is a positive percent
\ of the current increment on each side of the winner; divisor is at least two.
\ Independent weights are 0..100 exponents: score is count^(count-weight/100)
\ times median(roundness^(roundness-weight/100)/HFD^(2*size-weight/100)).
\ Zero removes a component from scoring, not from valid-star eligibility.
\ Defaults 50,5,100,100,100 preserve the original equation and refinement.
\ Return -1 for invalid settings, all-zero weights or an active sweep; no change.
Extern: int "C" configure_findfocus(
    int radius, int divisor, int count_weight, int roundness_weight, int size_weight
) ;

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
\ position, next start/end at best +/- floor(old increment*radius/100) clipped to
\ the original limits, and max(1,floor(old increment/divisor)). Sample both bounds next
\ time, including end when the spacing does not divide the interval.
\ Return -1 without writing outputs if no frame could win or the state/output
\ addresses are invalid. Every finish deactivates the sweep; start the next
\ sweep explicitly, with no retained scores or samples from this one.
Extern: int "C" finish_findfocus(
    int * best, int * start, int * end, int * increment
) ;
