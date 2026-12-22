#pragma once

class ITask {
 public:
  virtual ~ITask() = default;

  virtual const char* name() const = 0;

  // Start from setup and keep this object alive while its task is running.
  virtual bool start() = 0;
};
