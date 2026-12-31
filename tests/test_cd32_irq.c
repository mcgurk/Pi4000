/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <stdlib.h>
#include "cd32_drive.h"
#include "../machine/core/src/custom.c"
static aga_t *aga;
struct cd32_media cd32_disc;
static void lock(void) {}
static void unlock(void) {}
int cd32_enabled = 1, cd32_trace;
uint32_t cd32_fault_pc;
void cd32_event(const char *k, uint32_t p, uint32_t a, unsigned n, uint32_t v)
{ (void)k; (void)p; (void)a; (void)n; (void)v; }
#include "cd32_ports_host.h"
int main(void)
{
    aga = calloc(1,sizeof *aga);
    assert(aga);
    cd32_controller_reset();
    INTENA_write(aga,0xc008);
    cd32_controller_io(8,4,1,CD_SUB);
    assert(aga->ipl==2);
    aga_virtual_cia_irq(INTF_PORTS,1);
    aga_virtual_cia_irq(INTF_EXTER,1);
    cd32_controller_io(24,1,1,0);
    assert(!drive_irq(&console_drive) && aga->ipl==2 && (aga->intreq & INTF_EXTER));
    INTREQ_write(aga,INTF_PORTS);
    console_ports();
    assert(aga->ipl==2); /* CIA still asserted */
    aga_virtual_cia_irq(INTF_PORTS,0);
    assert(aga->ipl==2); /* Paula still latched */
    INTREQ_write(aga,INTF_PORTS); console_ports();
    assert(!aga->ipl && aga->intreq==INTF_EXTER);
    console_drive.pending |= CD_TX_END;
    cd32_controller_io(8,1,1,8);
    assert(aga->ipl==2);
    INTREQ_write(aga,INTF_PORTS); console_ports(); assert(aga->ipl==2);
    cd32_controller_io(29,1,1,0); INTREQ_write(aga,INTF_PORTS);
    console_ports(); assert(!aga->ipl);
    cd32_enabled=0;
    aga_virtual_cia_irq(INTF_PORTS,1); assert(aga->ipl==2);
    aga_virtual_cia_irq(INTF_PORTS,0); assert(aga->ipl==2);
    INTREQ_write(aga,INTF_PORTS); assert(!aga->ipl);
    free(aga);
}
