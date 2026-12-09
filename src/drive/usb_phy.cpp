// The USB PHY back on USB Serial/JTAG (usb_phy.h). Device only.

#include "usb_phy.h"

#include "soc/rtc_cntl_reg.h"
#include "soc/soc.h"

namespace usb_drive {

bool restoreSerialJtag() {
  // Two bits pick the PHY's controller: RTC_CNTL_SW_HW_USB_PHY_SEL (bit 20,
  // software chooses) and RTC_CNTL_SW_USB_PHY_SEL (bit 19, 1 = OTG), both 0
  // after a power-on (soc/rtc_cntl_reg.h). tinyusb_init() sets both
  // (usb_wrap_ll_phy_enable_external). Back to the reset value: the
  // hardware's choice, which on this chip (no eFuse set) is USB
  // Serial/JTAG; the same bits Arduino's usb_switch_to_cdc_jtag() clears.
  if ((REG_READ(RTC_CNTL_USB_CONF_REG) & RTC_CNTL_SW_HW_USB_PHY_SEL) == 0) return false;
  CLEAR_PERI_REG_MASK(RTC_CNTL_USB_CONF_REG,
                      RTC_CNTL_SW_HW_USB_PHY_SEL | RTC_CNTL_SW_USB_PHY_SEL | RTC_CNTL_USB_PAD_ENABLE);
  return true;
}

}  // namespace usb_drive
