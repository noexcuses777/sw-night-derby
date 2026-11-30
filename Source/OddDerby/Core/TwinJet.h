#pragma once
#include <algorithm>

namespace derby::event::jet {
inline double Ramp(double x) {
    const double u=std::clamp(x,0.,1.);
    return u*u*(3.-2.*u);
}
inline double Throttle(double u) {
    return Ramp((u-.15)/.14)-Ramp((u-.69)/.17);
}
inline double IntegratedRamp(double u,double begin,double width) {
    const double x=std::clamp((u-begin)/width,0.,1.);
    return width*x*x*x*(1.-.5*x)+std::max(0.,u-begin-width);
}
// Velocity is the displayed throttle times 3.15 m/s. Bleed the gained
// ground over six seconds after cutoff as the runner settles into pace.
inline double Distance(double seconds,double duration) {
    const double u=std::clamp(seconds/duration,0.,1.);
    return 3.15*duration*(IntegratedRamp(u,.15,.14)-IntegratedRamp(u,.69,.17))*
        (1.-Ramp((seconds-duration)/6.));
}
}
