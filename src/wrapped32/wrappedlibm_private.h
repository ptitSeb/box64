// SPDX-License-Identifier: MIT
#if !(defined(GO) && defined(GOM) && defined(GO2) && defined(DATA))
#error meh!
#endif

// Complex numbers are passed in as an address in the stack

GOW(acos, dEd)
GOW(acosf, fEf)
GOM(__acosf_finite, fEf) //%noE
GOM(__acos_finite, dEd)  //%noE
GOW(acosh, dEd)
GOW(acoshf, fEf)
GOM(__acoshf_finite, fEf) //%noE
GOM(__acosh_finite, dEd)  //%noE
#ifdef HAVE_LD80BITS
GOW(acoshl, DED)
#else
GOW2(acoshl, KEK, acosh)
#endif
#ifdef HAVE_LD80BITS
GOW(acosl, DED)
#else
GOW2(acosl, KEK, acos)
#endif
GOW(asin, dEd)
GOW(asinf, fEf)
GOM(__asinf_finite, fEf) //%noE
GOM(__asin_finite, dEd)  //%noE
GOW(asinh, dEd)
GOW(asinhf, fEf)
#ifdef HAVE_LD80BITS
GOW(asinhl, DED)
#else
GOW2(asinhl, KEK, asinh)
#endif
#ifdef HAVE_LD80BITS
GOW(asinl, DED)
#else
GOW2(asinl, KEK, asin)
#endif
GO(atan, dEd)
GOW(atan2, dEdd)
GOW(atan2f, fEff)
GOM(__atan2f_finite, fEff) //%noE
GOM(__atan2_finite, dEdd)  //%noE
#ifdef HAVE_LD80BITS
GOW(atan2l, DEDD)
#else
GOW2(atan2l, KEKK, atan2)
#endif
GOW(atanf, fEf)
GOW(atanh, dEd)
GOW(atanhf, fEf)
// __atanhf_finite
// __atanh_finite
#ifdef HAVE_LD80BITS
GOW(atanhl, DED)
#else
GOW2(atanhl, KEK, atanh)
#endif
#ifdef HAVE_LD80BITS
GOW(atanl, DED)
#else
GOW2(atanl, KEK, atan)
#endif
GOW(cabs, dEdd)     // only 1 arg, but is a double complex
GOW(cabsf, fEff)    // only 1 arg, but is a float complex
// cabsl    // Weak
//GOWS(cacos, pEps)   //%% complex
GOWM(cacosf, UEs)   //%noE
//GOWS(cacosh, pEps)  //%% complex
GOWM(cacoshf, UEs)  //%noE
// cacoshl  // Weak
// cacosl   // Weak
//GOW(carg, dEdd)     // 1arg, double complex
GOW(cargf, fEff)    // 1arg, float complex
// cargl    // Weak
//GOWS(casin, pEps)   //%%  complex
GOWM(casinf, UEs)   //%noE
//GOWS(casinh, pEps)  //%%  complex
GOWM(casinhf, UEs)  //%noE
// casinhl  // Weak
// casinl   // Weak
//GOWS(catan, pEps)   //%%   complex
GOWM(catanf, UEs)   //%noE
//GOWS(catanh, pEps)  //%%   complex
GOWM(catanhf, UEs)  //%noE
// catanhl  // Weak
// catanl   // Weak
GOW(cbrt, dEd)
GOW(cbrtf, fEf)
#ifdef HAVE_LD80BITS
GOW(cbrtl, DED)
#else
GOW2(cbrtl, KEK, cbrt)
#endif
//GOWS(ccos, pEps)    //%%   return complex
GOWM(ccosf, UEs)    //%noE return complex
//GOWS(ccosh, pEps)   //%%   return complex
GOWM(ccoshf, UEs)   //%noE return complex
// ccoshl   // Weak
// ccosl    // Weak
GOW(ceil, dEd)
GOW(ceilf, fEf)
#ifdef HAVE_LD80BITS
GOW(ceill, DED)
#else
GOW2(ceill, KEK, ceil)
#endif
//GOWS(cexp, pEps)     //%%   return complex
GOWM(cexpf, UEs)     //%noE return complex
// cexpl    // Weak
// cimag    // Weak
// cimagf   // Weak
// cimagl   // Weak
//GOS(clog, pEps)   //%% return a double complex, so ret 4
// clog10   // Weak
// __clog10
// clog10f  // Weak
// __clog10f
// clog10l  // Weak
// __clog10l
GOM(clogf, UEs)    //%noE float complex doesn't trigger the ret 4, but returns an u64!
// clogl    // Weak
// conj // Weak
// conjf    // Weak
// conjl    // Weak
GOW(copysign, dEdd)
GOW(copysignf, fEff)
#ifdef HAVE_LD80BITS
GOW(copysignl, DEDD)
#else
GOW2(copysignl, KEKK, copysign)
#endif
GOW(cos, dEd)
GOW(cosf, fEf)
GOW(cosh, dEd)
GOW(coshf, fEf)
GOM(__coshf_finite, fEf) //%noE
GOM(__cosh_finite, dEd)  //%noE
#ifdef HAVE_LD80BITS
GOW(coshl, DED)
#else
GOW2(coshl, KEK, cosh)
#endif
#ifdef HAVE_LD80BITS
GOW(cosl, DED)
#else
GOW2(cosl, KEK, cos)
#endif
//GOWS(cpow, pEpsvvvvs) //%% return complex
GOWM(cpowf, UEsvvs)   //%noE
// cpowl    // Weak
//GOS(cproj, pEps)    //%%   double complex
GOM(cprojf, UEs)    //%noE
// cprojl   // Weak
// creal    // Weak
// crealf   // Weak
// creall   // Weak
//GOWS(csin, pEps)    //%%   return complex
GOWM(csinf, UEs)    //%noE return complex
//GOWS(csinh, pEps)   //%%   return complex
GOWM(csinhf, UEs)   //%noE return complex
// csinhl   // Weak
// csinl    // Weak
//GOWS(csqrt, pEps)   //%%
GOWM(csqrtf, UEs)   //%noE
// csqrtl   // Weak
//GOWS(ctan, pEps)    //%%   return complex
GOWM(ctanf, UEs)    //%noE return complex
//GOWS(ctanh, pEps)   //%%   return complex
GOWM(ctanhf, UEs)   //%noE return complex
// ctanhl   // Weak
// ctanl    // Weak
// __cxa_finalize  // Weak
GOW(drem, dEdd)
GOW(dremf, fEff)
// dreml    // Weak
GOW(erf, dEd)
GOW(erfc, dEd)
GOW(erfcf, fEf)
#ifdef HAVE_LD80BITS
GOW(erfcl, DED)
#else
GOW2(erfcl, KEK, erfc)
#endif
GOW(erff, fEf)
#ifdef HAVE_LD80BITS
GOW(erfl, DED)
#else
GOW2(erfl, KEK, erf)
#endif
GOW(exp, dEd)
GOW(exp10, dEd)
GOW(exp10f, fEf)
// __exp10f_finite
// __exp10_finite
// exp10l   // Weak
GOW(exp2, dEd)
GOW(exp2f, fEf)
GOM(__exp2f_finite, fEf) //%noE
GOM(__exp2_finite, dEd)  //%noE
#ifdef HAVE_LD80BITS
GOW(exp2l, DED)
#else
GOW2(exp2l, KEK, exp2)
#endif
GOW(expf, fEf)
GOM(__expf_finite, fEf) //%noE
GOM(__exp_finite, dEd)  //%noE
#ifdef HAVE_LD80BITS
GOW(expl, DED)
#else
GOW2(expl, KEK, exp)
#endif
GOW(expm1, dEd)
GOW(expm1f, fEf)
#ifdef HAVE_LD80BITS
GOW(expm1l, DED)
#else
GOW2(expm1l, KEK, expm1)
#endif
GOW(fabs, dEd)
GOW(fabsf, fEf)
#ifdef HAVE_LD80BITS
GOW(fabsl, DED)
#else
GOW2(fabsl, KEK, fabs)
#endif
GOW(fdim, dEdd)
GOW(fdimf, fEff)
// fdiml    // Weak
GO(feclearexcept, iEi)
GO(fedisableexcept, iEi)
GO(feenableexcept, iEi)
GO(fegetenv, iEp)
GO(fegetexcept, iEv)
GO(fegetexceptflag, iEpi)
GO(fegetround, iEv)
GO(feholdexcept, iEp)
GO(feraiseexcept, iEi)
GOM(fesetenv, iEEp)
GO(fesetexceptflag, iEpi)
GO(fesetround, iEi)
GO(fetestexcept, iEi)
GOM(feupdateenv, iEEp)
GOW(finite, iEd)
// __finite
GOW(finitef, iEf)
GO(__finitef, iEf)
#ifdef HAVE_LD80BITS
GOW(finitel, iED)
#else
GOW2(finitel, iEK, finite)
#endif
#ifdef HAVE_LD80BITS
GO(__finitel, iED)
#else
GO2(__finitel, iEK, __finite)
#endif
GOW(floor, dEd)
GOW(floorf, fEf)
#ifdef HAVE_LD80BITS
GOW(floorl, DED)
#else
GOW2(floorl, KEK, floor)
#endif
GOW(fma, dEddd)
GOW(fmaf, fEfff)
#ifdef HAVE_LD80BITS
GOW(fmal, DEDDD)
#else
GOW2(fmal, KEKKK, fma)
#endif
GOW(fmax, dEdd)
GOW(fmaxf, fEff)
#ifdef HAVE_LD80BITS
GOW(fmaxl, DEDD)
#else
GOW2(fmaxl, KEKK, fmax)
#endif
GOW(fmin, dEdd)
GOW(fminf, fEff)
#ifdef HAVE_LD80BITS
GOW(fminl, DEDD)
#else
GOW2(fminl, KEKK, fmin)
#endif
GOW(fmod, dEdd)
GOW(fmodf, fEff)
GOM(__fmodf_finite, fEff) //%noE
GOM(__fmod_finite, dEdd)  //%noE
#ifdef HAVE_LD80BITS
GOW(fmodl, DEDD)
#else
GOW2(fmodl, KEKK, fmod)
#endif
GO(__fpclassify, iEd)
GO(__fpclassifyf, iEf)
GOW(frexp, dEdp)
GOW(frexpf, fEfp)
#ifdef HAVE_LD80BITS
GOW(frexpl, DEDp)
#else
GOW2(frexpl, KEKp, frexp)
#endif
GOW(gamma, dEd)
GOW(gammaf, fEf)
// __gammaf_r_finite
// gammal   // Weak
// __gamma_r_finite
// __gmon_start__  // Weak
GOW(hypot, dEdd)
GOW(hypotf, fEff)
GOM(__hypotf_finite, fEff) //%noE
GOM(__hypot_finite, dEdd)  //%noE
#ifdef HAVE_LD80BITS
GOW(hypotl, DEDD)
#else
GOW2(hypotl, KEKK, hypot)
#endif
GOW(ilogb, iEd)
GOW(ilogbf, iEf)
// ilogbl   // Weak
// __issignaling
// __issignalingf
// _ITM_deregisterTMCloneTable // Weak
// _ITM_registerTMCloneTable   // Weak
GO(j0, dEd)
GO(j0f, fEf)
// __j0f_finite
// __j0_finite
// j0l
GO(j1, dEd)
GO(j1f, fEf)
// __j1f_finite
// __j1_finite
// j1l
GO(jn, dEid)
GO(jnf, fEif)
// __jnf_finite
// __jn_finite
#ifdef HAVE_LD80BITS
GO(jnl, DEiD)
#else
GO2(jnl, KEiK, jn)
#endif
GOW(ldexp, dEdi)
GOW(ldexpf, fEfi)
#ifdef HAVE_LD80BITS
GOW(ldexpl, DEDi)
#else
GOW2(ldexpl, KEKi, ldexp)
#endif
GOW(lgamma, dEd)
GOW(lgammaf, fEf)
GOW(lgammaf_r, fEfp)
// __lgammaf_r_finite
#ifdef HAVE_LD80BITS
GOW(lgammal, DED)
#else
GOW2(lgammal, KEK, lgamma)
#endif
#ifdef HAVE_LD80BITS
GOW(lgammal_r, DEDp)
#else
GOW2(lgammal_r, KEKp, lgamma_r)
#endif
GOW(lgamma_r, dEdp)
// __lgamma_r_finite
DATAV(_LIB_VERSION, 4)
GOW(llrint, IEd)
GOW(llrintf, IEf)
// llrintl  // Weak
GOW(llround, IEd)
GOW(llroundf, IEf)
#ifdef HAVE_LD80BITS
GOW(llroundl, IED)
#else
GOW2(llroundl, IEK, llround)
#endif
GOW(log, dEd)
GOW(log10, dEd)
GOW(log10f, fEf)
GOM(__log10f_finite, fEf) //%noE
GOM(__log10_finite, dEd)  //%noE
#ifdef HAVE_LD80BITS
GOW(log10l, DED)
#else
GOW2(log10l, KEK, log10)
#endif
GOW(log1p, dEd)
GOW(log1pf, fEf)
#ifdef HAVE_LD80BITS
GOW(log1pl, DED)
#else
GOW2(log1pl, KEK, log1p)
#endif
GOW(log2, dEd)
GOW(log2f, fEf)
GOM(__log2f_finite, fEf) //%noE
GOM(__log2_finite, dEd)  //%noE
#ifdef HAVE_LD80BITS
GOW(log2l, DED)
#else
GOW2(log2l, KEK, log2)
#endif
GOW(logb, dEd)
GOW(logbf, fEf)
// logbl    // Weak
GOW(logf, fEf)
GOM(__logf_finite, fEf) //%noE
GOM(__log_finite, dEd)  //%noE
#ifdef HAVE_LD80BITS
GOW(logl, DED)
#else
GOW2(logl, KEK, log)
#endif
GOW(lrint, iEd)
GOW(lrintf, iEf)
// lrintl   // Weak
GOW(lround, iEd)
GOW(lroundf, iEf)
#ifdef HAVE_LD80BITS
GOW(lroundl, lED)
#else
GOW2(lroundl, lEK, lround)
#endif
// matherr  // Weak
GOW(modf, dEdp)
GOW(modff, fEfp)
// modfl    // Weak
GOW(nan, dEp)
GOW(nanf, fEp)
// nanl // Weak
GOW(nearbyint, dEd)
GOW(nearbyintf, fEf)
// nearbyintl   // Weak
GOW(nextafter, dEdd)
GOW(nextafterf, fEff)
#ifdef HAVE_LD80BITS
GOW(nextafterl, DEDD)
#else
GOW2(nextafterl, KEKK, nextafter)
#endif
GOW(nexttoward, dEdD)
GOW(nexttowardf, fEfD)
// nexttowardl  // Weak
GOW(pow, dEdd)
GOW(pow10, dEd)
GOW(pow10f, fEf)
#ifdef HAVE_LD80BITS
GOWM(pow10l, DED)   //%noE
#else
GOWM(pow10l, KEK)   //%noE
#endif
GOW(powf, fEff)
GOM(__powf_finite, fEff) //%noE
GOM(__pow_finite, dEdd)  //%noE
#ifdef HAVE_LD80BITS
GOW(powl, DEDD)
#else
GOW2(powl, KEKK, pow)
#endif
GOW(remainder, dEdd)
GOW(remainderf, fEff)
// __remainderf_finite
// __remainder_finite
// remainderl   // Weak
GOW(remquo, dEddp)
GOW(remquof, fEffp)
// remquol  // Weak
GOW(rint, dEd)
GOW(rintf, fEf)
#ifdef HAVE_LD80BITS
GOW(rintl, DED)
#else
GOW2(rintl, KEK, rint)
#endif
GOW(round, dEd)
GOW(roundf, fEf)
GO(roundeven, dEd)
GO(roundevenf, fEf)
#ifdef HAVE_LD80BITS
GOW(roundl, DED)
#else
GOW2(roundl, KEK, round)
#endif
GOW(scalb, dEdd)
GOW(scalbf, fEff)
// __scalbf_finite
// __scalb_finite
// scalbl   // Weak
GOW(scalbln, dEdi)
GOW(scalblnf, fEfi)
// scalblnl // Weak
GOW(scalbn, dEdi)
GOW(scalbnf, fEfi)
#ifdef HAVE_LD80BITS
GOW(scalbnl, DEDi)
#else
GOW2(scalbnl, KEKi, scalbn)
#endif
// __signbit
// __signbitf
DATAB(signgam, 4)
GOW(significand, dEd)
GOW(significandf, fEf)
// significandl // Weak
GOW(sin, dEd)
GOW(sincos, vEdpp)
GOW(sincosf, vEfpp)
// sincosl  // Weak
GOW(sinf, fEf)
GOW(sinh, dEd)
GOW(sinhf, fEf)
GOM(__sinhf_finite, fEf) //%noE
GOM(__sinh_finite, dEd)  //%noE
#ifdef HAVE_LD80BITS
GOW(sinhl, DED)
#else
GOW2(sinhl, KEK, sinh)
#endif
#ifdef HAVE_LD80BITS
GOW(sinl, DED)
#else
GOW2(sinl, KEK, sin)
#endif
GOW(sqrt, dEd)
GOW(sqrtf, fEf)
GOM(__sqrtf_finite, fEf) //%noE
GOM(__sqrt_finite, dEd)  //%noE
#ifdef HAVE_LD80BITS
GOW(sqrtl, DED)
#else
GOW2(sqrtl, KEK, sqrt)
#endif
GO(tan, dEd)
GOW(tanf, fEf)
GOW(tanh, dEd)
GOW(tanhf, fEf)
#ifdef HAVE_LD80BITS
GOW(tanhl, DED)
#else
GOW2(tanhl, KEK, tanh)
#endif
#ifdef HAVE_LD80BITS
GOW(tanl, DED)
#else
GOW2(tanl, KEK, tan)
#endif
GOW(tgamma, dEd)
GOW(tgammaf, fEf)
#ifdef HAVE_LD80BITS
GOW(tgammal, DED)
#else
GOW2(tgammal, KEK, tgamma)
#endif
GOW(trunc, dEd)
GOW(truncf, fEf)
#ifdef HAVE_LD80BITS
GOW(truncl, DED)
#else
GOW2(truncl, KEK, trunc)
#endif
GO(y0, dEd)
GO(y0f, fEf)
// __y0f_finite
// __y0_finite
// y0l
GO(y1, dEd)
GO(y1f, fEf)
// __y1f_finite
// __y1_finite
// y1l
GO(yn, dEid)
GO(ynf, fEif)
// __ynf_finite
// __yn_finite
#ifdef HAVE_LD80BITS
GO(ynl, DEiD)
#else
GO2(ynl, KEiK, yn)
#endif
