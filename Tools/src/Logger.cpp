#include "Logger.h"

Logger &Logger::get()
{
	static Logger instance;
	return instance;
}
