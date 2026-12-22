// SPDX-License-Identifier: MIT
#ifndef __RV64_LOCK__H__
#define __RV64_LOCK__H__
#include <stdint.h>

// Atomically store val at [p] if old [p] is ref; returns 0 if OK, 1 if not. p must be aligned
extern int rv64_lock_cas_d(void* p, int32_t ref, int32_t val);

// Atomically store val at [p] if old [p] is ref; returns 0 if OK, 1 if not. p must be aligned
extern int rv64_lock_cas_dd(void* p, int64_t ref, int64_t val);

// Atomically exchange value at [p] with val; returns old [p]
extern uintptr_t rv64_lock_xchg_dd(void* p, uintptr_t val);

// Atomically exchange value at [p] with val; returns old [p]
extern uint32_t rv64_lock_xchg_d(void* p, uint32_t val);

// Atomically store value to [p] only if [p] is NULL; returns old [p] value
extern uint32_t rv64_lock_storeifnull_d(void* p, uint32_t val);

// Atomically store value to [p] only if [p] is NULL; returns old [p] value
extern void* rv64_lock_storeifnull(void* p, void* val);

// Atomically store value to [p] only if [p] is ref; returns new [p] value (so val or old)
extern void* rv64_lock_storeifref(void* p, void* val, void* ref);

// Atomically store value to [p] only if [p] is ref; returns old [p] value (so ref or old)
extern void* rv64_lock_storeifref2(void* p, void* val, void* ref);

// Atomically store value to [p] only if [p] is ref; returns new [p] value (so val or old)
extern uint32_t rv64_lock_storeifref_d(void* p, uint32_t val, uint32_t ref);

// Atomically store value to [p] only if [p] is ref; returns old [p] value (so ref or old)
extern uint32_t rv64_lock_storeifref2_d(void* p, uint32_t val, uint32_t ref);

// Atomically decrement the byte at [p] (only if [p] is not 0)
extern void rv64_lock_decifnot0b(void* p);

// Atomic store (with memory barrier)
extern void rv64_lock_storeb(void* p, uint8_t b);

// Atomically increment the int at [p] only if it is 0; returns the old value of [p]
extern int rv64_lock_incif0(void* p);

// Atomically increment the int at [p]; returns the old value of [p]
extern int rv64_lock_inc(volatile void* p);

// Atomically decrement the int at [p] (only if [p] is not 0)
extern int rv64_lock_decifnot0(volatile void* p);

// Atomic store (with memory barrier)
extern void rv64_lock_store(void* p, uint32_t v);

// Atomic store (with memory barrier)
extern void rv64_lock_store_dd(void* p, uint64_t v);

// Atomic get (with memory barrier)
extern uint8_t rv64_lock_get_b(void* p);

// Atomic get (with memory barrier)
extern uint32_t rv64_lock_get_d(void* p);

// Atomic get (with memory barrier)
extern void* rv64_lock_get_dd(void* p);

// Not defined in assembler but in dynarec_rv64_functions
uint8_t rv64_lock_xchg_b(void* addr, uint8_t v);
extern int rv64_lock_cas_b(void* p, uint8_t ref, uint8_t val);
extern int rv64_lock_cas_h(void* p, uint16_t ref, uint16_t val);

#endif //__RV64_LOCK__H__
