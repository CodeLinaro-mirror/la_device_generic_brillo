//
// Copyright (C) 2015 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//

// Test app to record audio at the HAL layer.

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <vector>

#include <audio_utils/sndfile.h>
#include <android-base/logging.h>
#include <hardware/audio.h>
#include <hardware/hardware.h>
#include <pthread.h>

struct audioConfigs {
   audio_hw_device_t* audio_device;
   audio_io_handle_t handle;
   audio_devices_t input_device;
   audio_config_t config;
   audio_input_flags_t flags;
   const char* kStreamName = "input_stream";
   audio_source_t kInputSource;
   audio_stream_in_t* in_stream;
   char output_filename[256];
};

void *startInput (void *threadParams)
{
  int rc = 0;
  struct audioConfigs* params = (audioConfigs*) threadParams;

  // Open audio input stream.
  audio_stream_in_t* in_stream = nullptr;

  rc = params->audio_device->open_input_stream(params->audio_device, params->handle, params->input_device,
                                       &params->config, &in_stream, params->flags, params->kStreamName,
                                       params->kInputSource);
  if (rc) {
     printf("ERROR :::: Could not open input stream.\n" );
     pthread_exit(0);
  }

  // Get buffer size to get upper bound on data to read from the HAL.
  size_t buffer_size = in_stream->common.get_buffer_size(&in_stream->common);
  char *buffer;
  buffer = (char *)calloc(1, buffer_size);
  sleep(5);
  if (buffer == NULL)
     printf("malloc failed!!\n");

  printf("input opened, buffer = %p, size %zu\n", buffer, buffer_size);

  int num_channels = audio_channel_count_from_out_mask(params->config.channel_mask);

  int meta_offset = 32;
  time_t start_time = time(0);
  double kMaxLoopTime = 15;
  ssize_t bytes_read=-1;

  printf("Please speak into the microphone for %lf seconds.\n", kMaxLoopTime);

  FILE *fd = fopen(params->output_filename,"w");

  if(fd == NULL)
     printf("File open failed \n");
  if (params->flags == AUDIO_INPUT_FLAG_NONE)
      meta_offset = 0;

  while(true) {
    bytes_read = in_stream->read( in_stream, buffer, buffer_size);
    printf("bytes_read:%ld  length:%d timestamplsw: %d timestampmsw: %d\n", bytes_read, *(int *)buffer, *((int *)buffer + 2), *((int *)buffer + 3));
    fwrite(buffer+meta_offset, sizeof(char), buffer_size-meta_offset, fd);
    if(difftime(time(0), start_time) > kMaxLoopTime) {
       printf("Test timed out.\n");
       break;
    }
  }
  printf("After the while loop params->output_filename --%s \n", params->output_filename);
  // Close input stream and device.
  params->audio_device->close_input_stream(params->audio_device, in_stream);
  // Print instructions to access the file.
  printf("The audio recording has been saved to %s. Please use adb pull to get "
         "the file and play it using audacity. The audio data has the "
         "following characteristics:\nsample rate: %i\nformat: %d\n"
         "num channels: %i\n",
         params->output_filename, params->config.sample_rate, params->config.format, num_channels);

  pthread_exit(0);
  return NULL;
}

int main(int argc, char* argv[]) {
  if (argc < 2) {
    fprintf(stderr, "Usage: ./audio_hal_record_test device sample_rate file\n"
            "If the test passes, the noises made during would be recorded and "
            "configuration along with file location would be specified if test succeeds.\n"
            "Select one of the below recording preset or pass custom input.\n"
            "for inputs values applicabel check (system/media/audio/include/system/audio.h).\n"
            "***Recording Presets***\n"
            "1: device:0x80000004(built-in-mic), ch_mask:0xc(stereo), format:0x6(24_packed),\n"
                "SR:48000, flags:0x10, source:9, file_path:/data/rec1.raw\n"
            "2: device:0x80000004(built-in-mic), ch_mask:0x10(mono), format:0x1(16 bit),\n"
                "SR:48000, flags:0x10, source:9, file_path:/data/rec2.raw\n"
            "3: device:0x80000004(built-in-mic), ch_mask:0xc(stereo), format:0x1(16 bit),\n"
                "SR:16000, flags:0x10, source:9, file_path:/data/rec3.raw\n"
            "4: device:0x80000004(built-in-mic), ch_mask:0xc(stereo), format:0x1(16 bit),\n"
                "SR:48000, flags:0x0, source:0(default), file_path:/data/rec4.raw\n"
            "12: 1 & 2, 1234: 1,2,3 & 4 so on\n"
            "\n");
    return -1;
  }
  // Process command line arguments.
  int option = 4, i = 0;
  option = atoi(argv[1]);

  printf("selected option : %d\n", option);
  int thread_active[4] = {0};
  for (i=option; i>0; i/=10) {
      thread_active[(i%10) - 1] = 1;
  }
  LOG(INFO) << "Starting audio hal recording test.";
  int rc = 0;
  const hw_module_t* module = nullptr;

  // Load audio HAL.
  rc = hw_get_module_by_class(AUDIO_HARDWARE_MODULE_ID, "primary", &module);
  if (rc) {
    LOG(WARNING) << "Could not get primary hw module, trying usb. (" << strerror(rc) << ")";
    rc = hw_get_module_by_class(AUDIO_HARDWARE_MODULE_ID, "usb", &module);
    if (rc) {
      LOG(ERROR) << "Could not get hw module. (" << strerror(-rc) << ")";
      return -1;
    }
  }
  CHECK(module != nullptr);

  // Load audio device.
  audio_hw_device_t* audio_device = nullptr;
  rc = audio_hw_device_open(module, &audio_device);
  if (rc) {
    printf("Could not open hw device. %d", rc);
    return -1;
  }
  CHECK(audio_device != nullptr);

  struct audioConfigs thread1Params;
  thread1Params.audio_device = audio_device;
  thread1Params.handle = 0x999;
  thread1Params.input_device = AUDIO_DEVICE_IN_BUILTIN_MIC;
  thread1Params.config.channel_mask = AUDIO_CHANNEL_IN_STEREO;
  thread1Params.config.format = AUDIO_FORMAT_PCM_24_BIT_PACKED;
  thread1Params.config.sample_rate = 48000;
  thread1Params.flags = static_cast<audio_input_flags_t> (AUDIO_INPUT_FLAG_NONE|AUDIO_INPUT_FLAG_TIMESTAMP);
  thread1Params.kInputSource = AUDIO_SOURCE_UNPROCESSED;
  strcpy(thread1Params.output_filename, "/data/rec1.raw");

  struct audioConfigs thread2Params;
  thread2Params.audio_device = audio_device;
  thread2Params.handle = 0x998;
  thread2Params.input_device = AUDIO_DEVICE_IN_BUILTIN_MIC;
  thread2Params.config.channel_mask = AUDIO_CHANNEL_IN_MONO;
  thread2Params.config.format = AUDIO_FORMAT_PCM_16_BIT;
  thread2Params.config.sample_rate = 48000;
  thread2Params.flags = static_cast<audio_input_flags_t> (AUDIO_INPUT_FLAG_NONE|AUDIO_INPUT_FLAG_TIMESTAMP);
  thread2Params.kInputSource = AUDIO_SOURCE_UNPROCESSED;
  strcpy(thread2Params.output_filename, "/data/rec2.raw");

  struct audioConfigs thread3Params;
  thread3Params.audio_device = audio_device;
  thread3Params.handle = 0x997;
  thread3Params.input_device = AUDIO_DEVICE_IN_BUILTIN_MIC;
  thread3Params.config.channel_mask = AUDIO_CHANNEL_IN_STEREO;
  thread3Params.config.format = AUDIO_FORMAT_PCM_16_BIT;
  thread3Params.config.sample_rate = 16000;
  thread3Params.flags = static_cast<audio_input_flags_t> (AUDIO_INPUT_FLAG_NONE|AUDIO_INPUT_FLAG_TIMESTAMP);
  thread3Params.kInputSource = AUDIO_SOURCE_UNPROCESSED;
  strcpy(thread3Params.output_filename, "/data/rec3.raw");

  struct audioConfigs thread4Params;
  thread4Params.audio_device = audio_device;
  thread4Params.handle = 0x996;
  thread4Params.input_device = AUDIO_DEVICE_IN_BUILTIN_MIC;
  thread4Params.config.channel_mask = AUDIO_CHANNEL_IN_STEREO;
  thread4Params.config.format = AUDIO_FORMAT_PCM_16_BIT;
  thread4Params.config.sample_rate = 48000;
  thread4Params.flags = static_cast<audio_input_flags_t> (AUDIO_INPUT_FLAG_NONE);
  thread4Params.kInputSource = AUDIO_SOURCE_DEFAULT;
  strcpy(thread4Params.output_filename, "/data/rec4.raw");

  pthread_t tid[4];
  if (thread_active[0] == 1) {
      printf("before first thread create \n");
      pthread_create(&tid[0], NULL, startInput, (void *)&thread1Params);
  }
  if (thread_active[1] == 1) {
      printf("before second thread create \n");
      pthread_create(&tid[1], NULL, startInput, (void *)&thread2Params);
  }
  if (thread_active[2] == 1) {
      printf("before third thread create \n");
      pthread_create(&tid[2], NULL, startInput, (void *)&thread3Params);
  }
  if (thread_active[3] == 1) {
      printf("before fourth thread create \n");
      pthread_create(&tid[3], NULL, startInput, (void *)&thread4Params);
  }

  printf("waiting for threads exit \n");
  if (thread_active[0] == 1) {
      pthread_join(tid[0], NULL);
      printf("after first thread exit \n");
  }
  if (thread_active[1] == 1) {
      pthread_join(tid[1], NULL);
      printf("after second thread exit \n");
  }
  if (thread_active[2] == 1) {
      pthread_join(tid[2], NULL);
      printf("after third thread exit \n");
  }
  if (thread_active[3] == 1) {
      pthread_join(tid[3], NULL);
      printf("after fourth thread exit \n");
  }

  audio_hw_device_close(audio_device);

  LOG(INFO) << "Done with hal record test";
  return 0;
}
