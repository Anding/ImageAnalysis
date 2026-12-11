\ Capture-only native tilt and backfocus recorders share the StarRecord ABI but
\ own separate run contexts. The application owns directory creation, retained
\ image paths, physical screw/viewing conventions, operator events and autofocus.
\ These bindings do not acquire images, move equipment or calculate corrections.
\ All strings below are NUL-terminated before calling C; stars points to the
\ caller's 257-record buffer, terminated by zero positive_pixel_count.
\ C consumes every input synchronously, so buffers can be reused after return.
\ Status is 0 saved, -1 invalid input, -2 lifecycle error, -3 file I/O failure,
\ or -4 allocation failure. Report failures normally; no binding throws.
\ native\sensor_metrology.h is the authoritative ABI, schema and status source.

\ ( directory-z width height -- status ) Start tilt capture in an existing UUID
\ directory with fixed nonzero bitmap geometry. Existing datasets and active
\ tilt contexts are not replaced; backfocus and autofocus state are unchanged.
Extern: int "C" start_tilt_computation(
    char * directory, int width, int height
) ;

\ ( stars observation-json-z -- status ) Save every tilt star and flush one JSONL
\ observation. Supply a valid JSON object with event, image UUID/retained path,
\ TL/TR/BL/BR cumulative turns and acquisition metadata. C preserves that object
\ opaquely; repeated coordinates and empty star lists still get unique TSV files.
Extern: int "C" add_tilt_point( int * stars, char * observation_json ) ;

\ ( completion-json-z -- status ) Supply completed/interrupted state and final
\ confirmed tilt offsets in a valid JSON object. C writes completion and closes
\ the tilt run, including after an I/O failure; invalid JSON envelope leaves it
\ active. Flushing is CRT file visibility, not a power-loss durability guarantee.
Extern: int "C" finish_tilt_computation( char * completion_json ) ;

\ ( directory-z width height -- status ) Start independent backfocus capture in
\ an existing UUID directory. Geometry is fixed bitmap-local pixels; this neither
\ starts autofocus nor redirects any autofocus image or diagnostic writer.
Extern: int "C" start_backfocus_computation(
    char * directory, int width, int height
) ;

\ ( stars observation-json-z -- status ) Flush a backfocus observation and its
\ complete star list. The valid JSON object supplies event, image UUID/path,
\ three cumulative turns, acquisition metadata and the associated autofocus
\ UUID, acceptance and resulting focus position. C has no equipment awareness.
Extern: int "C" add_backfocus_point( int * stars, char * observation_json ) ;

\ ( completion-json-z -- status ) Record completed/interrupted state and final
\ confirmed backfocus offsets, then close only backfocus. A valid finish releases
\ its context even on I/O failure; no correction or best-focus value is returned.
Extern: int "C" finish_backfocus_computation( char * completion_json ) ;
