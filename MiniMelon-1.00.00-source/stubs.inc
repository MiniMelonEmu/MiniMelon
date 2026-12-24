namespace melonDS::Platform {
void SignalStop(StopReason reason, void* userdata) {}
std::string GetLocalFilePath(const std::string& filename) { return {}; }
bool LocalFileExists(const std::string& name) { return {}; }
bool CheckFileWritable(const std::string& filepath) { return {}; }
bool CheckLocalFileWritable(const std::string& filepath) { return {}; }
bool FileReadLine(char* str, int count, FileHandle* file) { return {}; }
u64 FileWriteFormatted(FileHandle* file, const char* fmt, ...) { return {}; }
void Log(LogLevel level, const char* fmt, ...) {}
Thread* Thread_Create(std::function<void()> func) { return {}; }
void Thread_Free(Thread* thread) {}
void Thread_Wait(Thread* thread) {}
Semaphore* Semaphore_Create() { return {}; }
void Semaphore_Free(Semaphore* sema) {}
void Semaphore_Reset(Semaphore* sema) {}
void Semaphore_Wait(Semaphore* sema) {}
bool Semaphore_TryWait(Semaphore* sema, int timeout_ms) { return {}; }
void Semaphore_Post(Semaphore* sema, int count) {}
Mutex* Mutex_Create() { return {}; }
void Mutex_Free(Mutex* mutex) {}
void Mutex_Lock(Mutex* mutex) {}
void Mutex_Unlock(Mutex* mutex) {}
bool Mutex_TryLock(Mutex* mutex) { return {}; }
void Sleep(u64 usecs) {}
u64 GetMSCount() { return {}; }
u64 GetUSCount() { return {}; }
void WriteNDSSave(const u8* savedata, u32 savelen, u32 writeoffset, u32 writelen, void* userdata) { dirty = 1; }
void WriteGBASave(const u8* savedata, u32 savelen, u32 writeoffset, u32 writelen, void* userdata) {}
void WriteFirmware(const Firmware& firmware, u32 writeoffset, u32 writelen, void* userdata) {}
void WriteDateTime(int year, int month, int day, int hour, int minute, int second, void* userdata) {}
void MP_Begin(void* userdata) {}
void MP_End(void* userdata) {}
int MP_SendPacket(u8* data, int len, u64 timestamp, void* userdata) { return {}; }
int MP_RecvPacket(u8* data, u64* timestamp, void* userdata) { return {}; }
int MP_SendCmd(u8* data, int len, u64 timestamp, void* userdata) { return {}; }
int MP_SendReply(u8* data, int len, u64 timestamp, u16 aid, void* userdata) { return {}; }
int MP_SendAck(u8* data, int len, u64 timestamp, void* userdata) { return {}; }
int MP_RecvHostPacket(u8* data, u64* timestamp, void* userdata) { return {}; }
u16 MP_RecvReplies(u8* data, u64 timestamp, u16 aidmask, void* userdata) { return {}; }
int Net_SendPacket(u8* data, int len, void* userdata) { return {}; }
int Net_RecvPacket(u8* data, void* userdata) { return {}; }
void Camera_Start(int num, void* userdata) {}
void Camera_Stop(int num, void* userdata) {}
void Camera_CaptureFrame(int num, u32* frame, int width, int height, bool yuv, void* userdata) {}
void Mic_Start(void* userdata) {}
void Mic_Stop(void* userdata) {}
int Mic_ReadInput(s16* data, int maxlength, void* userdata) { return {}; }
AACDecoder* AAC_Init() { return {}; }
void AAC_DeInit(AACDecoder* dec) {}
bool AAC_Configure(AACDecoder* dec, int frequency, int channels) { return {}; }
bool AAC_DecodeFrame(AACDecoder* dec, const void* input, int inputlen, void* output, int outputlen) { return {}; }
bool Addon_KeyDown(KeyType type, void* userdata) { return {}; }
void Addon_RumbleStart(u32 len, void* userdata) {}
void Addon_RumbleStop(void* userdata) {}
float Addon_MotionQuery(MotionQueryType type, void* userdata) { return {}; }
DynamicLibrary* DynamicLibrary_Load(const char* lib) { return {}; }
void DynamicLibrary_Unload(DynamicLibrary* lib) {}
void* DynamicLibrary_LoadFunction(DynamicLibrary* lib, const char* name) { return {}; }
}
