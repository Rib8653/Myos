/* RibOS - arm64 exception handling. */
#include "arm64.h"

static const char *const types[16] = {
    "Synchronous (SP0)", "IRQ (SP0)", "FIQ (SP0)", "SError (SP0)",
    "Synchronous", "IRQ", "FIQ", "SError",
    "Synchronous (lower EL)", "IRQ (lower EL)", "FIQ (lower EL)", "SError (lower EL)",
    "Synchronous (AArch32)", "IRQ (AArch32)", "FIQ (AArch32)", "SError (AArch32)",
};

static const char *ec_name(uint32_t ec)
{
    switch (ec) {
    case 0x00: return "Unknown reason / undefined instruction";
    case 0x07: return "FP/SIMD access trapped";
    case 0x0E: return "Illegal execution state";
    case 0x15: return "SVC instruction";
    case 0x16: return "HVC instruction";
    case 0x17: return "SMC instruction";
    case 0x18: return "System register access trapped";
    case 0x20: case 0x21: return "Instruction abort (bad jump?)";
    case 0x22: return "PC alignment fault";
    case 0x24: case 0x25: return "Data abort (bad pointer?)";
    case 0x26: return "Stack alignment fault";
    case 0x2C: return "Floating point exception";
    case 0x2F: return "SError";
    case 0x3C: return "BRK instruction";
    default:   return "Exception";
    }
}

void exception_handler(frame_t *f)
{
    if (f->type == 5 || f->type == 1) {
        gic_handle_irq();
        return;
    }
    if (f->type == 8 || f->type == 9) {     /* from a program */
        user_exception(f);
        return;
    }
    uint32_t ec = (f->esr >> 26) & 0x3F;
    panic("%s: %s\n"
          "ESR=%08lx  ELR=%016lx\n"
          "FAR=%016lx  SPSR=%08lx\n"
          "X0=%016lx  X1=%016lx\n"
          "X29=%016lx  X30=%016lx",
          types[f->type & 15], ec_name(ec), (unsigned long)f->esr, (unsigned long)f->elr,
          (unsigned long)f->far, (unsigned long)f->spsr, (unsigned long)f->x[0], (unsigned long)f->x[1],
          (unsigned long)f->x[29], (unsigned long)f->x[30]);
}
