# AGENTS.md

These rules apply to every C++ source file and header of the worker, that is, the files matched by the `CLANG_FORMAT_PATHS` constant in `scripts/clang-scripts.mjs` (`src/`, `include/`, `test/`, `fuzzer/` and `mocks/`).

Every rule states a criterion. The cases, names and snippets that come with a rule illustrate that criterion, they never delimit it: a line that does not literally match any of them is judged by the criterion, never treated as uncovered because it is not listed. Only a list that a rule explicitly calls exhaustive (such as the headers provided by `common.hpp`) is closed.

## Editing

- Every edit is checked, once made, against every rule of this file, not just against the one that motivated it. A change on one line very often makes another rule apply to the lines around it: a local made `const` joins the `const` group above it and loses the blank line that separated it, a renamed or moved declaration changes the paragraph it belongs to, a removed statement leaves two declarations that must now go together, a new type needs its own `#include`. So the unit that is edited and checked is the whole paragraph the change lives in, from the blank line before it to the blank line after it, never the changed line alone.

## Building

- Build the worker with `MEDIASOUP_LOCAL_DEV=true make` and its tests with `MEDIASOUP_LOCAL_DEV=true make test`.
- Never use `npm install` / `npm ci` to build the worker: without `MEDIASOUP_LOCAL_DEV` their `postinstall` deletes the build directory, the downloaded subprojects and the local PIP/Meson/Ninja (`cleanWorkerArtifacts()` in `../npm-scripts.mjs`).

## Class members and constructors

- A member that the constructor must set gets no default initializer in the `.hpp`, so that the compiler complains if a constructor forgets it.
- A member whose value comes verbatim from a constructor argument is set in the member initializer list, never assigned in the constructor body.
- If every constructor is guaranteed to set a member, whether in the initializer list or in its body, the member gets no default initializer in the `.hpp`: the constructor always overwrites it, so a default would be dead code.
- A member that not every constructor sets (several constructors, or a default constructor) keeps its default initializer, unless its type already default-constructs to a defined value (a class or struct whose fields all have default initializers, `std::string`, containers, smart pointers...). Then no `{}` is added, since it would change nothing.
- A member whose initial value is a constant that does not depend on any argument gets that value as its initializer in the `.hpp`, not in the initializer list. The exception is a constant that the `.cpp` defines (in its `/* Static. */` block) or includes from another header (such as `RTC::Consts`): the member is perfectly well initialized with it in the initializer list, and the constant is never moved into the class, nor its header included from the `.hpp`, just to make it visible there.
- A `std::optional` member that starts empty gets no initializer at all: `std::optional<uint16_t> frameNumber;`, never `{ std::nullopt }`, which is what it already is.
- The initializer list follows the declaration order of the members. Never reorder members to fit the initializer list.
- `explicit` goes only on constructors that can be called with a single argument (one parameter, or several with all but the first defaulted), never on one that takes none or that always takes several.

## `const` members

- Every member that is set in the constructor and never written again is `const`: `const T x` for values, `T* const x` for pointers (including `listener` and `shared`), `const std::unique_ptr<T>` for owned objects, `const std::function<...>` for callbacks.
- Before making a member `const`, check that it is not written from subclasses, not passed by non-const reference, and not mutated through non-const methods.
- Do not make members `const` in value types that are copied, assigned, swapped or stored in containers that need assignment (`std::vector` erase/insert, `ankerl::unordered_dense` maps, `std::optional` reassignment, etc.), nor in wire-format structs (RTCP, SCTP, STUN headers).
- Making a member `const` never moves it: it stays where it was in the class, with `const` added and nothing else.

## Ownership

- New code avoids manual memory management: no `new`/`delete` on raw pointers. The exception is the static factories of a class (`Parse()`, `ParseStrict()`, `Factory()`), which create the object with `new` and return it as an owning raw pointer, as every parser and builder of RTP, RTCP, SCTP, ICE and the codecs does. Whatever is allocated, or returned as an owning raw pointer by a factory (`Parse()`, `ParseStrict()`, `Clone()`, `Factory()`...), goes straight into a `std::unique_ptr` (`const` unless it is later `reset()`), created with `std::make_unique()` when it is our own allocation. This applies everywhere: classes, functions, tests and fuzzers.
- A `Xxx::Parse()` or `Xxx::Factory()` call that is expected to fail and return `nullptr` is checked directly, never stored in a `std::unique_ptr`, since nothing was allocated: `REQUIRE(!RTC::SCTP::SackChunk::Parse(buffer, sizeof(buffer)));`.
- An object owned by a class is held in a `std::unique_ptr`, never as a raw pointer with `new`/`delete`.
- If it is created once in the constructor and never replaced, the `std::unique_ptr` is `const` and is created in the initializer list (a ternary is fine when it is optional and the condition is known at construction).
- If it is created lazily, conditionally with complex logic, or replaced during the object's life, the `std::unique_ptr` is not `const` and is set with `reset()` or `std::make_unique()`.
- A destructor does not `clear()` containers nor `reset()` smart pointers that the destruction of the members empties or destroys right afterwards anyway. Before removing one, follow every chain of calls that destroying that member starts, to its end: the destructors of the owned objects, of their own members, and everything any of them triggers (calls to listeners or to any other object, callbacks, closed handles), and then whatever those calls trigger in turn. Every object that any link of a chain touches must still be alive at the moment the chain runs, whether it is the owner, another member of the owner, an object reached through one of them or a third party. Moving a destruction changes that moment:
  - Implicit destruction happens after the destructor body, in reverse declaration order, so by then everything the body deleted and every member declared after this one is already gone. In a base class, the subclass is gone too.
  - `std::unique_ptr::reset()` nulls the pointer before destroying the object, unlike `delete` followed by `= nullptr`, so a chain that reads that same pointer finds it null.
  - Example: in `WebRtcTransport`, destroying the ICE server notifies the removal of every tuple, the transport then closes the TCP connection of each one, and those connections belong to TCP servers that the destructor body deletes. Destroying the ICE server implicitly, after the body, would make that chain touch deleted TCP connections, even though nothing in it calls the destroyed member back.
  - A callback that libuv defers to a later loop iteration (`uv_close()`, a pending send) is not part of the chain, but whatever it touches when it runs must not depend on the destroyed objects either.
- Constructors have side effects too: they may register something that must be unique while it lives (a timer label, a channel handler id, a bound port). So replacing an owned object is not order free. Assigning a new `std::unique_ptr` over an existing one (`ptr = std::make_unique<T>(...)`, `map[key] = std::make_unique<T>(...)`) constructs the new object while the old one is still alive and destroys the old one only afterwards, unlike `delete` of the old one followed by `new`. Whenever code is changed so that an object is created or destroyed at another moment, check what both its constructor and its destructor register, release or trigger, and keep the original order (for example `map.erase(key)` before creating the replacement) with a comment saying why.
- Where destruction order matters (for example, a DTLS transport that must go before the sockets, or an ICE server whose destructor closes TCP connections of servers deleted later in the same destructor), keep an explicit `reset()` in the destructor at the place where the `delete` would have been, with a comment saying why it must go there.
- Exceptions: libuv handles (`uv_*_t`), which are freed in the `uv_close()` callback, and raw buffers created with `new[]`.

## Timers

- `TimerHandleInterface` and `BackoffTimerHandleInterface` instances are owned through `std::unique_ptr`, created with `shared->CreateTimer()` / `shared->CreateBackoffTimer()`, preferably in the initializer list.
- Compare the timer received in `OnTimer()` against `this->timer.get()`.
- Do not call `Stop()` on a timer right before destroying it: its destructor already closes it.
- Timer labels are derived, never invented: the file's class name in kebab-case, then the purpose taken from the member name without `Timer`/`Periodic` (`inactivityCheckPeriodicTimer` in `RtpStreamRecv` -> `"rtp-stream-recv-inactivity-check"`). A label never ends in `-timer`, `-timeout` or `-periodic`, except to tell apart two timers of the same class.

## Includes

- Every `.hpp` includes `"common.hpp"`.
- A `.cpp` includes `"common.hpp"` only if it has no paired `.hpp` (tests, `main.cpp`, fuzzers).
- A `.cpp` never re-includes a header that its paired `.hpp` already includes.
- The standard headers provided by `common.hpp`, which are exactly `<algorithm>`, `<cinttypes>`, `<cstddef>`, `<cstdint>`, `<functional>`, `<memory>`, `<optional>` and `<utility>`, are never included again, neither in a `.cpp` nor in a `.hpp`. Others (`<vector>`, `<deque>`, `<map>`, `<string>`...) are included directly where used.
- A type newly used in a file gets its own `#include`. Never rely on transitive includes (except through the paired `.hpp`).
- Whenever code is touched, check the includes of the file: none missing and none left over.
- A standard header that provides functions or utilities rather than a type of its own name (`<cstring>`, `<cstdlib>`, `<cmath>`, `<limits>`, `<sstream>`...) carries a comment listing what is used from it, with `()` for functions: `#include <cstring> // std::memcmp(), std::memcpy()`. Headers named after the type they provide (`<vector>`, `<string>`, `<map>`...) take no comment.

## Class layout

- Class constants (`static constexpr` members) go at the very top of the class body. Nested types (`struct`, `class`, `enum`, `using`) go right after them, before any method, under their own access specifier. A class constant whose type uses a nested type goes after that nested type.
- Static methods, `public` and `private` alike, go right after the nested types, before the constructors and every instance method, each group under its own access specifier, never sharing a block with instance methods. In the `.cpp` they go in a `/* Class methods. */` block before the `/* Instance methods. */` one.
- `static const` members (`Logger::Pid`, lookup tables such as `ChunkType2String`...) are not class constants for this rule: they go together with the rest of the static data members, in the block right after the static methods.
- In the declaration of a class, every block of methods and every block of members that are not methods (`static constexpr` and `static const` constants, static and instance data members) starts with its own `public:`, `protected:` or `private:` line, even when the previous block has the same access. Methods and members that are not methods never share a block. That line has a blank line above it, unless it is the first line of the class body.
- A struct is public by default, so its public blocks take no `public:` line, neither the first one nor the ones after it: they are just separated by a blank line. As in a class, methods and members that are not methods never share a block. Only its `protected` and `private` blocks start with their `protected:` or `private:` line, and a public block that comes after one of them starts with `public:`, since it would not be public otherwise.
- A doc comment in the declaration of a class or a struct, of a nested type (`enum`, `using`...), of a method or of a member that is not a method, is always a multiline `/** ... */` comment: `/**` alone on its line, each line of text starting with ` * `, and `*/` alone on its line, even for a single sentence. It is never `//`. Not every method or member needs one.
- Methods (`public`, `protected` or `private`, static or not): each declaration, documented or not, is separated from the next one by a blank line. A doc is glued to the declaration it documents, so that blank line goes above the `/**` of the next method. Parameter docs take a dash: `@param nowMs - Current time.`. The result takes `@returns`, never `@return`. Continuation lines of either are indented three spaces.
- Members that are not methods (`public`, `protected` or `private`, `static constexpr` and `static const` constants, static and instance data members): they follow one another with no blank line between them, documented or not, except around a comment that applies to several members (see below).

  ```cpp
  	private:
  		/**
  		 * Length of the descriptor as received.
  		 */
  		const uint8_t length;
  		/**
  		 * Whether the descriptor in the packet no longer is the one received.
  		 */
  		bool rewritten{ false };
  		bool extendedDescriptorFieldsPresent{ false };
  ```

- A comment that applies to several members (`// Parsed values.`, `// Mandatory fields.`, `// Fields in the Dependency Descriptor extension.`...) is a single `// Xxxx.` line, starting with an uppercase letter and ending with a period, with a blank line above it (none when it goes right after the `public:`, `protected:` or `private:` line, or is the first line of the body) and a blank line below it. These are the only blank lines allowed between members that are not methods. Any other comment above a member is glued to it, documents that member alone, and is a `/** ... */` doc.
- Such a comment says something about what those members are. A comment that only says where they come from (`// Passed by argument.`, `// Allocated by this.`) or that they are the rest (`// Others.`) is never written: the `const` and the initializer list already tell where a member comes from, and nothing keeps that comment true. The only exception is a `// Others.` right after a group comment that does say something, since it closes that group so that the members below it are not read as part of it.

  ```cpp
  	public:
  		// Fields in the Dependency Descriptor extension.

  		const bool endOfFrame;
  		const uint16_t frameNumber;

  		// Parsed values.

  		const bool isKeyFrame;
  ```
- A comment that applies to a whole block of methods, such as the ones inherited from a base class or a listener, or the callbacks fired by libuv, follows the same shape: a single `// Xxxx.` line right after the `public:`, `protected:` or `private:` line that opens the block, with a blank line below it. It is never a `/* ... */` comment, and never goes above the access specifier line.

  ```cpp
  	public:
  		// Pure virtual methods inherited from RTC::Producer::Listener.

  		void OnProducerReceiveData(RTC::Producer* producer, size_t len) override;
  ```

- `@remarks` goes alone on its line (no colon, no text after it), and its content goes on the following lines as dash items (`- `), with continuation lines indented two spaces.
- Storage and constants private to a `.cpp` (buffers, `static constexpr`, `static const` and `thread_local` objects) go at the top of the file, in a `/* Static. */` block inside the namespace of the code that uses them, or at file scope if that code has no namespace. All of them, constants (`static constexpr`, `static const`, `thread_local const`) and non-const storage (`static`, `static thread_local`) alike, are named in `UpperCamelCase`, as `.clang-tidy` requires (`GlobalConstantCase`, `GlobalVariableCase`): `static std::mutex GlobalSyncMutex;`. Only the static data members of a class are `camelBack` (`ClassMemberCase`): `thread_local uint32_t Packet::nextMediasoupPacketId`. None of them is ever declared as a `static` local inside a function or method. The only exception is `fuzzer/`, whose `Fuzz()` methods keep them as `static` locals because some of them are objects with constructors that should not run at program startup. That exception is a leftover rather than a real need: the same happens in `src/` and `test/`, which follow the rule anyway.

## Functions and statements

- Every function and method defined in a `.cpp` starts with `MS_TRACE()` (`MS_TRACE_STD()` in the `Channel` classes and other code that uses the `_STD` variants). This does not apply to the fuzzers (`fuzzer/`).
- Local declarations inside a function or at file scope: `constexpr` first, then `const`, then non-const, with a blank line between the `const` and the non-const groups. A declaration that starts with `const` belongs to the `const` group, even if only its pointee is `const` (`const uint8_t* ptr`). So does a `const` pointer, even though the declaration does not start with `const` (`T* const ptr`, `auto* const ptr`). This also applies when a line is made `const`: it moves up into the `const` group.
- None of the above applies to the members of a class or a struct in the `.hpp`: there members go in the order that makes sense to whoever reads the class, and a `const` member stays in its place with `const` added and nothing else. It is not moved up and not separated with a blank line.

  ```cpp
  	private:
  		int64_t minBitrate{ 0 };
  		const int64_t startBitrate;
  		int64_t maxBitrate{ Types::BitrateInfinite };
  ```

- Code is split into paragraphs with blank lines, one per step: a declaration is not glued to the first thing done with it, an action is not glued to the assert/`REQUIRE` that checks it, and a check is not glued to the next action. Whatever belongs to the same step stays together, for example several consecutive calls on the same object, the assignments that fill its fields, or several consecutive `REQUIRE`s.
- Consecutive statements are grouped without a blank line only when they act on the same thing: calls on the same object (`manager->ProducerRtpStream(...);` then `manager->UpdateTargetLayers(...);`), assignments to members of the same object or struct (`params.ssrc = ...;` then `params.clockRate = ...;`), calls to the same or a similar function (`receiveSenderReport(rtpStream0.get(), ...);` then `receiveSenderReport(rtpStream1.get(), ...);`, and also consecutive calls to different functions or helper lambdas that form a single step, such as `runHandshake(client, server, fingerprint);` then `checkConnected(client, server);`, even when the second one checks what the first one did: the rule that an action is not glued to the check that follows it is about an assert or a `REQUIRE()`, not about a call to a helper), or similar assignments to different variables, such as several assignments that together record one result (`newDominantC2 = c2;` then `newDominantId = id;`). Statements on different objects are separated by a blank line (`listener.keyFrameRequestCount = 0;`, blank line, `manager->RequestKeyFrame();`), and so are a call to a function and a call to a method of an instance (`packet->SetSsrc(...);`, blank line, `feedRtpStreamRecv(...);`).
- A declaration, `const` or not, is separated by a blank line from whatever is done with it afterwards, including the assignments that fill its fields: `Params params;`, blank line, then `params.ssrc = ...;`.
- Every `case` (and every `default` that does something) of a `switch` opens its own braced block: the label on its own line, then `{`, its statements and `}` on lines of their own, also when it holds a single statement. A `default` that does nothing is written `default:;`.
- A statement that leaves the block (`return`, `break`, `continue`, `throw`, and any macro that throws or leaves it, such as `MS_THROW_ERROR()`, `MS_THROW_TYPE_ERROR()`, `MS_THROW_NOT_FOUND_ERROR()` and their `_STD` variants) always has a blank line before it, unless it is the first statement of its block.
- Inside a function body or at file scope, a comment above a declaration starts a new paragraph: the blank line goes above the comment, never below the declaration it documents. The declarations that follow without a comment of their own stay glued to it. This does not apply to the members of a class or a struct, which follow the "Class layout" rules.
- Everything that can be `const` is `const`, including `const auto` locals and `const T&` parameters.
- A pointer parameter whose pointee the function does not modify is `const T*`. The pointer itself is never made `const` in a parameter (`T* const`): that `const` is not part of the signature and tells the caller nothing.
- In a listener callback, the pointer to the object emitting it, and to any entity that the listeners manage (`RTC::Producer`, `RTC::Consumer`, `RTC::TcpConnection`...), is never `const T*`: `OnDataProducerPaused(RTC::DataProducer* dataProducer)`, `OnTransportProducerClosed(RTC::Transport* transport, RTC::Producer* producer)`. The emitter cannot assume what the listener, usually its parent and owner, wants to do with it, which may be something non-const, such as closing the object because the event is wrong in its current state. The only exception is a callback that just queries the listener for a value (`OnDataConsumerNeedBufferedAmount()`) and is invoked from a const method of the emitter, which takes `const T*`.
- The other pointer parameters of a listener callback, data that the emitter owns or passes along (packets, addresses, keys...), are `const T*` whenever possible, since the listener is not expected to modify them: `OnProducerSendRtcpPacket(RTC::Producer* producer, const RTC::RTCP::Packet* packet)`.
- `auto` or an explicit type is decided by one criterion: can whoever reads the line tell the type from the line itself? If yes, `auto`. If not, spell the type out. The line shows the type when the right-hand side names it (a cast, `std::make_unique()`, a function or method whose name says what it returns), or when the name of the variable, read together with what it is assigned from, makes the type obvious: it is named after the member, field, container or entry it comes from, whatever word it adds before or after that name. These are descriptions of the criterion, not a closed list of allowed cases: any line where the type is evident qualifies, and a line that does not literally match one of them is judged by the criterion, never rejected for not matching. Iterators and similar types whose spelled-out name adds nothing for the reader are always `auto`.
- Class methods, static or not, and namespace functions always start with an uppercase letter, `constexpr` ones included: `GenerateCrcTables()`, never `generateCrcTables()`. Only functions with internal linkage in a `.cpp`, that is, file-scope `static` functions (libuv and OpenSSL callbacks and similar) and functions in an anonymous namespace, start with a lowercase letter: `onCloseTcp()`.
- A method of the class itself is called without `this->`: `Send(...)`, never `this->Send(...)`. `this->` is only for members: `this->bufferBuilder`.
- A `static` constant of a class (`static constexpr` or `static const`) declared in its `.hpp` always carries the class prefix, in every mention, also inside the class's own methods: `StunPacket::FixedHeaderLength`, never `FixedHeaderLength`.
- Value getters are named `GetXxx()`. Boolean getters are named `IsXxx()` / `HasXxx()`. A getter that returns a count may be named `CountXxx()` instead (`CountOnAssociationClosedCalls()`), since the verb already says that it returns a number.
- Never `&foo` to take an address: use `std::addressof(foo)`.
- Never a C-style cast, not even `(void)` to discard a result: use the C++ cast that applies (`static_cast<T>(...)`, `static_cast<void>(...)`, `reinterpret_cast<T>(...)`...).
- Never reach through an iterator (`it->second.field`): bind a named reference or copy first.
- Never use `.first` / `.second` inline: bind them to a named variable first (`const bool inserted = set.insert(x).second;`).
- Use a structured binding whenever both members of a pair or tuple are used: `for (const auto& [key, portRange] : mapPortRanges)`, never `const auto& key = kv.first;` plus `const auto& portRange = kv.second;`.
- A loop over every element of a container is range-based: `for (const auto& codec : this->codecs)`. An index or an iterator stays only when the loop needs it: to index another container in parallel, to erase while iterating, to cover part of the range, or to use the position itself.
- Aggregates are built with designated initializers: `{ .ssrc = ssrc, .lastSeq = seq }`, never `{ ssrc, seq }` (clang-tidy `modernize-use-designated-initializers`).
- Never a trailing comma after the last element of a braced list (initializer lists, designated initializers, enums...): `{ 1, 2, 3 }`, never `{ 1, 2, 3, }`.
- Never write the `struct` keyword before a variable, parameter or return type: `RttBackoff rttBackoff;`, never `struct RttBackoff rttBackoff;`. The only exception is where a function with the same name hides the type, as with `struct stat` and `struct sigaction` (POSIX declares the `stat()` and `sigaction()` functions, and without the keyword it does not compile). There it stays, with a one-line comment saying why, so that it is not "fixed" in a later pass.
- Every lambda states its return type explicitly, `-> void` included. Hence a lambda never takes `auto` parameters (clang-tidy `fuchsia-trailing-return` rejects a trailing return type on a generic lambda): spell out the parameter type, e.g. `const std::pair<const uint16_t, OutgoingStream>& entry` for a `std::map` entry.
- Integer variables, members, parameters and constants use a fixed-width type (`int8_t` ... `int64_t`, `uint8_t` ... `uint64_t`) or `size_t` for sizes, never plain `int`, `unsigned int` or `unsigned`. The type is chosen by the range of the value and by what it is mixed with, so that it is not compared or combined with another type of different signedness, which MSVC and GCC warn about: a count of RTP packets that is added to a `uint16_t` sequence number is a `uint16_t`, a count compared with `.size()` is a `size_t`. Plain `int` stays only where it is imposed from outside: the signature of `main()`, an `override` of a method that takes `int`, an API that takes or returns `int` (`Utils::IP::GetAddressInfo()`, `AF_INET`, `Catch::Session::run()`), or a `static_cast<int>()` that makes a stream print a `uint8_t` as a number.
- Integer literals have no unsigned suffix (`0`, not `0u`), unless the suffix is needed: the value does not fit in an `int`, or the literal must not be an `int` (e.g. so that a template argument is deduced as an unsigned type). When needed, the suffix is uppercase: `4711U`, never `4711u`.
- A value given to a floating point type is written as a floating point literal of that type, never as an integer one: `0.0F` or `80.0F` for a `float`, `0.0` for a `double`, the suffix uppercase. This matters most when the conversion happens inside a template, such as an argument for a `std::optional<float>` parameter or an element of a `std::vector<float>`: MSVC warns about the conversion there (C4244) and the Windows CI build turns it into an error, while clang and GCC say nothing, so a clean build on macOS or Linux proves nothing.
- Bitwise operations (`<<`, `>>`, `&`, `|`, `^`, `~`) work on unsigned operands, including operands that only become signed through integer promotion (a `uint8_t` or `uint16_t` shifted becomes an `int`). Make the operand unsigned at no runtime cost: `uint32_t{ byte } << 8`, `(uint32_t{ chunk } >> 13) & 0x03`, or test a bit with a mask instead of shifting it down (`(buffer[0] & 0x20) == 0`, not `((buffer[0] >> 5) & 0x01) == 0`). If the result must be signed, shift unsigned and convert the result: `static_cast<int64_t>(uint64_t{ 0x3FB93 } << 30)`. This applies even when the value is provably non-negative and there is no real bug: it is fixed this way, never silenced with `NOLINT(bugprone-signed-bitwise)`. The only exception is an operation that needs signed semantics on purpose (an arithmetic right shift of a possibly negative value), which keeps its `NOLINTNEXTLINE` with a comment saying why.
- A `NOLINT` only goes on code that is already correct, and that is proven before adding it. For `cppcoreguidelines-pro-bounds-avoid-unchecked-container-access`, find what bounds each index: a size check, an `MS_ASSERT`, a `REQUIRE()`, the loop condition, a `std::min()`. If nothing does (for example a test helper doing `items[0]` or `items.front()` without checking that `items` is not empty), the guard is missing and gets added (a `REQUIRE()` in tests; in production code, ask first), it is not silenced.
- `NOLINTNEXTLINE(<check>)` goes right above each physical line that is flagged, also inside a statement split across several lines. `NOLINTBEGIN(<check>)` / `NOLINTEND(<check>)` is only for a run of consecutive lines that all make the flagged access, such as a group of `REQUIRE()`s on `items[0]`, `items[1]`..., placed after the `REQUIRE(items.size() == N)` that guarantees them, with a blank line in between. It never wraps a loop, a whole block or lines that do something else.
- A `NOLINTNEXTLINE(<check>)` with no other comment above it has a blank line above it. One that goes right after a comment is glued to it, with nothing in between (no blank line and no empty `//` line):

  ```cpp
  // the first outstanding DATA chunk sent to that address."
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
  if (toBeSent[0].first == ...)
  ```
- Write `Utils::Foo`, never `::Utils::Foo`.
- Access `std::optional` with `.value()`, not `*opt`.
- In production code, as in tests, an access to a `std::optional` that `bugprone-unchecked-optional-access` flags gets `// NOLINTNEXTLINE(bugprone-unchecked-optional-access)` right above it, but only once it has been proven that the optional always has a value there. Read every path that reaches the access until finding what guarantees it: a `has_value()` check, an earlier assignment, a constructor that throws when the value is missing, another member whose value implies this one (a `type` that is only SCTP when `sctpStreamParameters` is set), an `MS_ASSERT`, the caller. The checker only sees a `has_value()` check in the same function, so most of those guarantees are invisible to it and the access is flagged anyway. If nothing guarantees the value, the access is a bug: it is fixed, never silenced (ask first). A proven access gets the `NOLINT` and nothing else: no local variable pulled out, no restructuring of the code around it.

  ```cpp
  // The constructor throws if any encoding lacks `ssrc`.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  this->mediaSsrcs.push_back(encoding.ssrc.value());
  ```

- A function whose result the caller must check (e.g. a `bool` telling whether it did its job) is declared `[[nodiscard]]`, so that ignoring it fails at compile time instead of relying on the caller to remember.
- Use the `std::ranges` version of an algorithm whenever there is one, passing the container itself when the algorithm covers all of it (`std::ranges::fill(container, value)`, not `std::fill(std::begin(container), std::end(container), value)`).

## Robustness

- No input coming from the API or the network may crash the worker. `MS_ASSERT` aborts in release builds too, so it is only for invariants that hold by construction. Inputs are validated at the boundary and rejected with `MS_THROW_TYPE_ERROR`.
- Never use `assert()`, always `MS_ASSERT()`. `assert()` disappears in release builds, so an invariant it checks is not checked in production.

## Comments and logs

- All code text is in English.
- A comment inside a function body is always written with `//`, also when it spans several lines or quotes a diagram or an RFC excerpt. `/* */` and `/** */` are never used there: `/** */` is only for the documentation of declarations, and `/* */` only for the section markers of a `.cpp` (`/* Static. */`, `/* Instance methods. */`...), for argument names in calls (`/*isRtx*/ false`) and, in tests, for the single `/* Xxxx. */` line that opens each stage of a test (`/* Serialize it. */`, `/* Clone it. */`, `/* Parse itself and compare. */`...). Those stage markers stay as `/* */`, and the comments inside each stage are `//` as anywhere else.
- A comment must help whoever reads the file cold. Do not write comments that only record a discussion, and do not add references to projects the code may have been ported from. References already in the code stay.
- Never turn a point raised while working on a change into a comment: why a header was chosen over another, why something is measured one way and not another, what an earlier version did wrong. If the code is right, it needs no note defending it.
- No semicolons in log messages or comments: use a comma in logs and split into sentences in comments.
- A comment naming a C++ entity (member, variable, function, type) wraps it in backticks: `maxForwarded`, `ClearDropped()`. Single quotes are for what is not a C++ entity: char literals (`'R'`), API and protocol string values (`'completed'`, `'trace'`, `'apt'`) and quoted compiler messages.
- Use ASCII `->`, never the Unicode arrow.
- Prefer `MS_WARN_TAG()` / `MS_WARN_2TAGS()` over `MS_DEBUG_DEV()` for conditions worth seeing in production.

## Tests (Catch2)

- Everything a test needs is defined inside the `SCENARIO` body, never at file level, neither `static` nor inside an anonymous `namespace`: helpers are lambdas, mock listeners and other helper types are local classes, and constants are local `constexpr`. Something goes at file level only if several `SCENARIO`s in the same file share it.
- Inside the `SCENARIO` body, the local `constexpr` constants go first, then the local classes, then the objects and the helper lambdas, the same order as in a class body. The only thing that goes before all of them is the call that resets the shared test buffers (`rtpCommon::ResetBuffers()`, `sctpCommon::ResetBuffers()`...), since any of those declarations may already use the buffers.
- Inside a `SECTION` (or a `SCENARIO` without them), the object under test (the instance of the class the test file is about) is declared right after the local `constexpr` constants, before any `const` local, even though it is not `const`. It is what the section is about, so it leads.
- A constant or a helper lambda that a local class uses is declared `static` and goes with the constants, before the classes: a local class cannot odr-use the automatic variables of the enclosing function. A constant is `static constexpr`, a lambda is `static const`. The same goes for a constant that a lambda without captures uses by reference (calling a method on it, passing it to a `const T&` parameter, comparing it inside a `REQUIRE()`, whose operands Catch2 takes by `const T&`): that odr-uses it, which a lambda can only do with a variable it captures or one that is `static`. The `static` ones go before the ones that are not, as static members go before instance ones in a class: a constant made `static` moves up above the non-`static` ones, with its comment.
- A default argument, of a lambda or of a method or constructor of a local class, never names a variable declared in the `SCENARIO` body, not even a `static constexpr` one. GCC rejects any block-scope variable there, `static` or not (`local variable 'X' may not appear in this context`), even though clang accepts it, so a clean clang build proves nothing. Such a parameter takes no default and every call passes the value, or, in a method or constructor of a local class, an overload without that parameter calls the one taking it.
- A lambda is never declared `constexpr`, anywhere in the worker: it is a function, not a compile-time value, and a lambda without captures is constant-initialized anyway. The only exception is a lambda that really is called in a constant expression (a `static_assert`, a template argument, the initializer of another `constexpr`).
- Never `using namespace RTC;`: fully qualify names.
- A `SCENARIO` or `SECTION` name is a single string literal, never split into adjacent literals.
- A `SECTION` name that mentions a method of the class the test file is about prefixes it with the class name, in every mention, also when the `SCENARIO` is named after that class: `SECTION("SubchannelsCodec::EncodeSubchannels() and SubchannelsCodec::DecodeSubchannels() work with an empty original payload")`, never `SECTION("EncodeSubchannels() and DecodeSubchannels() work with an empty original payload")`. The prefix is the class name without its namespaces (`SdesPacket::Parse()`, not `RTC::RTCP::SdesPacket::Parse()`). A `SECTION` that tests a method names it.
- Accessing a `std::optional` after `REQUIRE(opt.has_value())` needs `// NOLINTNEXTLINE(bugprone-unchecked-optional-access)`. The check flags all three forms, `*opt`, `opt->field` and `opt.value()`: using `.value()` does not avoid it, and the `REQUIRE()` above does not help because the checker does not see through the Catch2 macro.
- When there are several accesses to the same optional, bind the value once with a single `NOLINT` instead of repeating it per access, the same way as with iterators:

  ```cpp
  REQUIRE(loss.has_value());

  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  const auto& lossValue = loss.value();

  REQUIRE(lossValue.expectedPackets == 100);
  ```

- The check diagnoses the access itself, whatever is done with the result, and only a `has_value()` check with an early exit in the same function counts as a guard. So an access with no such guard always gets the `NOLINT`, even when the value is guaranteed by other means (a default member initializer, a `REQUIRE()`, the caller) and even when it is stored in a `const auto`:

  ```cpp
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  const auto maxInitRetransmissions = a.sctpOptions.maxInitRetransmissions.value();
  ```

- A clean `make tidy` run does not prove that an access needs no `NOLINT`: in very large functions (such as the `SCENARIO` of `TestAssociation.cpp`) the analysis gives up silently and reports nothing, and the warning appears as soon as the function shrinks. The only exception is an access inside a lambda, which the check never reports, so it takes no `NOLINT`.
- Before calling a test file done, search it for `.value()`, `->` and `*` on optionals and check one by one that each access has its `NOLINT` or comes from an already bound value.
- Use the existing mocks (`mocks::MockShared`, `mocks::MockTimerHandle`, `mocks::MockBackoffTimerHandle`) instead of writing new ones.
- A test expectation states what the code must do. Never change an expected value, widen a tolerance or loosen an assertion just because the code now produces something else.
