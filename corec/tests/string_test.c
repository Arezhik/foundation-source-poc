#include <corec/str/str.h>

#if !defined(strcasecmp) && defined(_WIN32)
#define strcasecmp _stricmp
#endif

#if defined(UNICODE)
#include <corec/helpers/charconvert/charconvert.h>
struct charconv *ToStr;
struct charconv *FromStr;
#endif

#include <stdio.h>

static void print_format_result(const char *Format, const char *String, const char *corec)
{
    printf("Format %-8s: ",Format);
    if (strcasecmp(String,corec) != 0)
        printf("failed '%s' != '%s'\n",String,corec);
    else
        printf("passed '%s'\n",String);
}

static void compare_float(const char *Format, const char *String, double Value)
{
    tchar_t tString[512];
    const tchar_t *format;
    char *corec;
#if defined(UNICODE)
    tchar_t tFormat[64];
    char corecString[512];
#endif

#if defined(UNICODE)
    CharConvTS(FromStr,tFormat,TSIZEOF(tFormat),Format);
    format = tFormat;
#else
    format = Format;
#endif
    stprintf_s(tString,TSIZEOF(tString),format,Value);

#if defined(UNICODE)
    CharConvST(ToStr,corecString,sizeof(corecString),tString);
    corec = corecString;
#else
    corec = tString;
#endif

    print_format_result(Format,String,corec);
}

static void compare_integer(const char *Format, const char *String, int Value)
{
    tchar_t tString[512];
    const tchar_t *format;
    char *corec;
#if defined(UNICODE)
    tchar_t tFormat[64];
    char corecString[512];
#endif

#if defined(UNICODE)
    CharConvTS(FromStr,tFormat,TSIZEOF(tFormat),Format);
    format = tFormat;
#else
    format = Format;
#endif
    stprintf_s(tString,TSIZEOF(tString),format,Value);

#if defined(UNICODE)
    CharConvST(ToStr,corecString,sizeof(corecString),tString);
    corec = corecString;
#else
    corec = tString;
#endif

    print_format_result(Format,String,corec);
}

static void compare_ptr(const char *Format, const char *String, intptr_t Value)
{
    tchar_t tString[512];
    const tchar_t *format;
    char *corec;
#if defined(UNICODE)
    tchar_t tFormat[64];
    char corecString[512];
#endif

#if defined(UNICODE)
    CharConvTS(FromStr,tFormat,TSIZEOF(tFormat),Format);
    format = tFormat;
#else
    format = Format;
#endif
    stprintf_s(tString,TSIZEOF(tString),format,Value);

#if defined(UNICODE)
    CharConvST(ToStr,corecString,sizeof(corecString),tString);
    corec = corecString;
#else
    corec = tString;
#endif

    print_format_result(Format,String,corec);
}

/* Format is the call-site literal so snprintf satisfies -Wformat-nonliteral.
   Value is copied once. %p takes void *, so the pointer helper casts only the
   libc call; stprintf_s still receives the original intptr_t. */
#define test_float(Format, Value) \
    do { \
        char mf_libc_[512]; \
        double mf_value_ = (Value); \
        snprintf(mf_libc_,sizeof(mf_libc_),(Format),mf_value_); \
        compare_float((Format),mf_libc_,mf_value_); \
    } while (0)

#define test_integer(Format, Value) \
    do { \
        char mf_libc_[512]; \
        int mf_value_ = (Value); \
        snprintf(mf_libc_,sizeof(mf_libc_),(Format),mf_value_); \
        compare_integer((Format),mf_libc_,mf_value_); \
    } while (0)

#define test_ptr(Format, Value) \
    do { \
        char mf_libc_[512]; \
        intptr_t mf_value_ = (Value); \
        snprintf(mf_libc_,sizeof(mf_libc_),(Format),(void *)mf_value_); \
        compare_ptr((Format),mf_libc_,mf_value_); \
    } while (0)

int main(int UNUSED_PARAM(argc),char** argv)
{
#if defined(UNICODE)
    ToStr = CharConvOpen(NULL,CHARSET_DEFAULT);
    FromStr = CharConvOpen(CHARSET_DEFAULT,NULL);
#endif

    test_ptr("%p",(intptr_t)argv);
    test_ptr("%p",0xA1234);
    test_ptr("%10p",0xA1234);
    test_ptr("%-10p",0xA1234);

    test_float("%g",100.25);
    test_float("%f",100.25);
    test_float("%f",0.25);
    test_float("%.014g",100.25);
    test_float("%14g",100.25);
    test_float("%15f",99.2500000000001); // fail
    test_float("%15g",10.2500000000001); // fail
    test_float("%14g",-0.25); // fail
    test_float("%14.4g",0.25); // fail
    test_float("%14.4g",0.2512345); // fail
    test_float("%14.0g",0.25); // fail
    test_float("%015.5g",0.25); // fail
    test_float("%.014g",1000000000.25);
    test_float("%03.014g",10.25);
    test_float("%.14f",10.250000000000005); // fail
    test_float("%.15f",10.250000000000005); // fail
    test_float("%.1f",.99); // fail
    test_float("%03.1f",10.25); // fail
    test_float("%03.1f",-10.25); // fail
    test_float("%03.1g",-10.25); // fail

    test_integer("%6d",25);
    test_integer("%06d",25);
    test_integer("%06d",-25);

#if 0 // integer too long
    test_integer("%15d",25);
    test_integer("%015d",25);
#endif

#if 0 // length align not supported with numbers
    test_integer("%-6d",25);
    test_integer("%-15d",25);
    test_float("%-14g",0.25);
#endif

#if 0 // infinite loops !
    test_float("%e",100.25);
    test_float("%E",100.25);
#endif

#if defined(UNICODE)
    CharConvClose(ToStr);
    CharConvClose(FromStr);
#endif

    return 0;
}
