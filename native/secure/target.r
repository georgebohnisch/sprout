#include "Dialogs.r"
resource 'DLOG' (129) {
    {180, 220, 332, 552}, documentProc, visible, noGoAway, 0, 129, "Test Dialog", centerMainScreen
};
resource 'DITL' (129) {
    {
        {18, 20, 40, 306}, StaticText { disabled, "Synthetic dialog" };
        {54, 20, 76, 250}, CheckBox { enabled, "Preview" };
        {100, 18, 124, 124}, Button { disabled, "Unavailable" };
        {100, 196, 124, 306}, Button { enabled, "Done" };
    }
};
#include "../bench/target.r"
