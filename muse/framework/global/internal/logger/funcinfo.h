/*
MIT License

Copyright (c) 2023 Igor Korsukov

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#ifndef KORS__FI_H
#define KORS__FI_H

#include <base/algo.h>
#include <base/str_view.h>

#ifndef KORS_FUNC_SIG
#if defined(_MSC_VER)
#define FUNC_SIG __FUNCSIG__
#else
#define FUNC_SIG __PRETTY_FUNCTION__
#endif
#endif

#define FUNCNAME kors::funcinfo::funcNameBySig(FUNC_SIG)
#define CLASSNAME kors::funcinfo::classNameBySig(FUNC_SIG)
#define CLASSFUNC kors::funcinfo::classFuncBySig(FUNC_SIG)
#define MODULENAME kors::funcinfo::moduleNameBySig(FUNC_SIG)

namespace kors::funcinfo {

//! NOTE Signature maybe like:
//! * ReturnType funcName(...)
//! * ReturnType some_ns::maybesub::funcName(...)
//! * ReturnType Class::funcName(...)
//! * ReturnType some_ns::maybesub::Class::funcName(...)
constexpr base::StrView funcNameBySig(base::StrView sig) {
    constexpr base::StrView Colon("::");
    constexpr base::StrView ArgBegin("(");
    constexpr base::StrView Space(" ");

    base::usize endFunc = sig.find_first_of(ArgBegin);
    if (endFunc == base::StrView::npos) {
        return sig;
    }

    base::usize beginFunc = sig.find_last_of(Colon, endFunc);
    if (beginFunc == base::StrView::npos) {
        beginFunc = sig.find_last_of(Space, endFunc);
    }

    if (beginFunc == base::StrView::npos) {
        beginFunc = 0;
    } else {
        beginFunc += 1;
    }

    return sig.substr(beginFunc, (endFunc - beginFunc));
}

//! NOTE Signature maybe like:
//! * ReturnType Class::funcName(...)
//! * ReturnType some_ns::maybesub::Class::funcName(...)
constexpr base::StrView classNameBySig(base::StrView sig) {
    constexpr base::StrView Colon("::");
    constexpr base::StrView ArgBegin("(");
    constexpr base::StrView Space(" ");

    base::usize endFunc = sig.find_first_of(ArgBegin);
    if (endFunc == base::StrView::npos) {
        return sig;
    }

    base::usize beginFunc = sig.find_last_of(Colon, endFunc);
    if (beginFunc == base::StrView::npos) {
        return base::StrView();
    }

    base::usize beginClassColon = sig.find_last_of(Colon, beginFunc - 2);
    base::usize beginClassSpace = sig.find_last_of(Space, beginFunc - 2);

    base::usize beginClass = base::StrView::npos;
    if (beginClassColon == base::StrView::npos) {
        beginClass = beginClassSpace;
    } else if (beginClassSpace == base::StrView::npos) {
        beginClass = beginClassColon;
    } else {
        beginClass = base::max(beginClassColon, beginClassSpace);
    }

    if (beginClass == base::StrView::npos) {
        beginClass = 0;
    } else {
        beginClass += 1;
    }

    return sig.substr(beginClass, (beginFunc - 1 - beginClass));
}

//! NOTE Signature maybe like:
//! * ReturnType Class::funcName(...)
//! * ReturnType some_ns::maybesub::Class::funcName(...)
constexpr base::StrView classFuncBySig(base::StrView sig) {
    constexpr base::StrView Colon("::");
    constexpr base::StrView ArgBegin("(");
    constexpr base::StrView Space(" ");

    base::usize endFunc = sig.find_first_of(ArgBegin);
    if (endFunc == base::StrView::npos) {
        return sig;
    }

    base::usize beginFunc = sig.find_last_of(Colon, endFunc);
    if (beginFunc == base::StrView::npos) {
        return funcNameBySig(sig);
    }

    base::usize beginClassColon = sig.find_last_of(Colon, beginFunc - 2);
    base::usize beginClassSpace = sig.find_last_of(Space, beginFunc - 2);

    base::usize beginClass = base::StrView::npos;
    if (beginClassColon == base::StrView::npos) {
        beginClass = beginClassSpace;
    } else if (beginClassSpace == base::StrView::npos) {
        beginClass = beginClassColon;
    } else {
        beginClass = base::max(beginClassColon, beginClassSpace);
    }

    if (beginClass == base::StrView::npos) {
        beginClass = 0;
    } else {
        beginClass += 1;
    }

    return sig.substr(beginClass, (endFunc - beginClass));
}

//! NOTE Signature should be like
//! ReturnType xxx::modulename::maybesub::ClassName::methodName()
constexpr base::StrView moduleNameBySig(base::StrView sig) {
    constexpr base::StrView ArgBegin("(");
    constexpr base::StrView Space(" ");
    constexpr base::StrView Colon("::");

    base::usize endFunc = sig.find_first_of(ArgBegin);
    if (endFunc == base::StrView::npos) {
        return sig;
    }

    base::usize beginFunc = sig.find_last_of(Space, endFunc);
    if (beginFunc == base::StrView::npos) {
        return base::StrView();
    }

    base::usize beginModule = sig.find_first_of(Colon, beginFunc) + 2;
    if (beginModule == base::StrView::npos) {
        return base::StrView();
    }

    base::usize endModule = sig.find_first_of(Colon, beginModule);
    if (endModule == base::StrView::npos) {
        return base::StrView();
    }

    return sig.substr(beginModule, (endModule - beginModule));
}

} // namespace kors::funcinfo

#endif // KORS__FI_H
