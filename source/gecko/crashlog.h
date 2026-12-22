#ifndef _CRASHLOG_H_
#define _CRASHLOG_H_

#ifdef __cplusplus
extern "C" {
#endif

/* A crash (the exception screen) is noted in memory, which survives the restart that follows it,
   and written to WiiFlow's log at the next start */
void CrashLog_Init(void);	// before anything else uses MEM2
void CrashLog_Report(void);	// once the log is set up

#ifdef __cplusplus
}
#endif

#endif
