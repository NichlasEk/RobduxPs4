#include <stdint.h>
typedef uint32_t u_int32_t;
typedef union {long double value;struct {uint32_t lswlo,lswhi,mswlo,mswhi;} parts32;} ieee_quad_shape_type;
#define nan_mix(x,y) (((x)+0.0L)+((y)+0))
_Static_assert(__LDBL_MANT_DIG__==113&&sizeof(long double)==16,"binary128 required");

_Static_assert(__BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__,"little-endian binary128 layout");
