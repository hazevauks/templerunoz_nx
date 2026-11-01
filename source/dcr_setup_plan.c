/* dcr_setup_plan.c -- Temple Run: Oz's part of the first launch: its setup
 * plan for the runtime's dcr_setup.c.
 *
 * The runtime's dcr_setup.c does the work from this plan: the APK rewritten
 * stored when its assets/ are compressed (1500 of the 1586 entries under
 * assets/bin/Data are deflated in 1.7.0, and Unity would inflate each one at
 * every read), then the three libraries, then classes.txt, then "Starting
 * the game".
 *
 * The bar, in permille of the whole first launch:
 *     0- 800  the APK rewritten uncompressed (by bytes written)
 *   800- 820  the rewritten copy checked
 *   820- 960  libmain / libunity / libmono unpacked (by bytes)
 *   960- 990  the Java class list
 *        1000 the game starts
 *
 * .setup keys, which must not change (or every player unpacks again once):
 * libmain.so, libunity.so, libmono.so, classes.txt. MIT.
 */
#include "dcr_setup.h"
#include "rt_settings.h"

static const char *const k_libs[] = {"libmain.so", "libunity.so", "libmono.so"};

const RtSetupPlan port_setup_plan = {
    .libs = k_libs,
    .nlibs = sizeof k_libs / sizeof k_libs[0],
    .libs_what = "Unpacking the game's libraries",
    .apk_requirement = "This port needs the 32-bit ARM (armeabi-v7a) build of Temple Run: Oz,\n"
                       "version 1.7.0: use an APK of that version.",
    .libs_p0 = 820,
    .libs_p1 = 960,
    .classes_p0 = 960,
    .classes_p1 = 990,
    .store_apk_prefix = "assets/",
    .store_p0 = 0,
    .store_p1 = 800,
};
