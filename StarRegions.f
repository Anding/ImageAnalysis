\ Native, stateless 3x3 HFD measurements for supervised live calibration.
\ Caller owns the current/baseline zero-terminated StarRecord tables, keeps
\ image geometry/settings consistent, and frees frames only after this call.
\ Outputs are nine row-major uint32 counts, nine matched counts, nine C doubles
\ for median HFD and nine C doubles for median matched-star change (pixels).
\ NaN values mark insufficient measurements; negative changes mean sharper.
\ A zero baseline pointer requests only absolute HFD values for the first image.
\ No capture, autofocus, file writing or run state belongs to this binding.
Extern: int "C" measure_star_regions(
    int * current, int * baseline, int width, int height,
    int * counts, int * matched, double * medians, double * deltas
) ;
