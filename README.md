# cmdg: Extended VT100 Emurator

## Overview

![](https://raw.githubusercontent.com/mb3h/cmdg/master/snapshot-4.png)

![](https://raw.githubusercontent.com/mb3h/cmdg/master/snapshot-3.png)

![](https://raw.githubusercontent.com/mb3h/cmdg/master/snapshot-2.png)

![](https://raw.githubusercontent.com/mb3h/cmdg/master/snapshot-1.png)

This is VT100 emurator, where it expands escape sequence for drawing not only text but also image.
(Implements based on private code written old for Windows)

Main purpose is to assist writing small graphical tool enough command-line tool extend.
It helps the case that you want to run on smaller workingset than using HTML, need more intaractive input or find more advantage in keyboard using.
(I used for seeing address in movie file and monitoring remote server screen)


## Getting Started

```bash
# renew suitable './configure'
aclocal ; autoheader ; automake -a -c ; autoconf

# create Makefile
./configure

# build
make

# startup
src/cmdg
```


## TODO

CONSOLE MANAGEMENT
- [x] status bar: show memory usage
- [x] infinite backlog (as much as memory limited) (available from KEYBOARD)
- [x] save backlog (path specified by cmdg.conf "save_path_prefix")
- [ ] save backlog (path specified by GUI: file choosing dialog)
- [ ] load backlog
- [ ] swap out backlog (between storage and memory)

DRAWING FLEXIBILITY
- [ ] allow getting current font size (share memory or socket, supply sample code not under AGPL3.0 constraint)
- [ ] expand fixed image format (PNG etc.)
- [ ] add variable image format (custom: 8801ALU, V9938 etc.)
- [ ] allow modifying escape sequence for entering image-out

FAIL-SAFE
- [ ] add how to send image data not embedding (shared memory, socket etc.)

PLATFORM EXPANDING
- [ ] GTK+3.0 support

REMOTING
- [ ] SSH2 support (temporary disabled now version)


## Lastly

Thanks a lot achievement of Graphviz dot tools, Vim, and more.

## Notes

README Updated on:2026-12-12


## Personal Announce

I'm looking for a software job.
You can make sure the below in source codes at this project.

- How do I figure out readablity, maintainability and givings.
- How do I care balancing and trading off among them.
- How do I detect bug more early.

Recent source coding is supposed to show newest skill sets.
If you feel like my skill sets fits something valuable for your requirement, I appreciate it if you contact me on E-mail address in this resume.

[resume.pdf](https://raw.githubusercontent.com/mb3h/cmdg/master/pdf/resume.pdf)

Now I'm working under pretty not good contract (outside of software), so I have a lot of constraints about time and funds.
I want to change them better and improve software development world by my idea.

My (subjective) strong points are realizing, creating new idea, applying and debugging.
Although "Full-Remote" in resume might be hard now, I hope good correspondence.
