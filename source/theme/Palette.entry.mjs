import { Hct, SchemeTonalSpot, argbFromHex, hexFromArgb } from "@material/material-color-utilities";

// Material 3 tonal-spot scheme, generated locally from a single seed color.
export function palette(seed, dark) {
    const scheme = new SchemeTonalSpot(Hct.fromInt(argbFromHex(seed)), dark, 0.0);
    const role = name => hexFromArgb(scheme[name]);
    return {
        primary: role("primary"),
        contentOnPrimary: role("onPrimary"),
        primaryContainer: role("primaryContainer"),
        contentOnPrimaryContainer: role("onPrimaryContainer"),
        secondaryContainer: role("secondaryContainer"),
        contentOnSecondaryContainer: role("onSecondaryContainer"),
        surface: role("surface"),
        surfaceContainerLowest: role("surfaceContainerLowest"),
        surfaceContainerLow: role("surfaceContainerLow"),
        surfaceContainer: role("surfaceContainer"),
        surfaceContainerHigh: role("surfaceContainerHigh"),
        surfaceContainerHighest: role("surfaceContainerHighest"),
        contentOnSurface: role("onSurface"),
        contentOnSurfaceVariant: role("onSurfaceVariant"),
        outline: role("outline"),
        outlineVariant: role("outlineVariant"),
        error: role("error"),
        inverseSurface: role("inverseSurface"),
        inverseOnSurface: role("inverseOnSurface")
    };
}
