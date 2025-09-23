#include "nd_file.h"
#include "nd_string.h"

#ifdef __ND_WIN32__
#include <io.h>
#else
#include<sys/stat.h>
#endif

void
nd_file_close(ND_FILE fd)
{
#ifdef __ND_WIN32__
	CloseHandle(fd);
#else
	close(fd);
#endif
}

nd_int_t
nd_file_read(ND_FILE fd, void *buf, size_t buf_len, size_t *rd_len)
{
#ifdef __ND_WIN32__
	DWORD comp = 0;
	if (!ReadFile(fd, buf, buf_len, &comp, NULL))
		return -1;
	*rd_len = comp;
	return 0;
#else
	size_t comp = 0;
	while (comp < buf_len) {
		ssize_t  r = read(fd, buf + comp, buf_len - comp);
		if (r < 0) {
			if (EINTR != errno)
				return -1;
		}
		else if (r == 0) {
			/// eof		
			break;
		}
		else {
			comp += r;
			*rd_len = comp;
		}
	}
	return 0;
#endif
}

nd_int_t
nd_file_write(ND_FILE fd, void *buf, size_t buf_len, size_t *wr_len)
{
#ifdef __ND_WIN32__
	DWORD comp = 0;
	BOOL ret = WriteFile(fd, buf, buf_len, &comp, NULL);
	*wr_len = comp;
	if (!ret || comp != buf_len)
		return -1;
	return 0;
#else
    size_t comp = 0;
	while (comp < buf_len) {
		ssize_t r = write(fd, buf + comp, buf_len - comp);
		if (r <= 0) {
			if (EINTR != errno)
				return -1;
		}
		else {
			comp += r;
			*wr_len = comp;
		}
	}
	return 0;
#endif
}

nd_int_t
nd_file_seek(ND_FILE fd, nd_uint64_t npos)
{
#ifdef __ND_WIN32__
	LARGE_INTEGER pos, new_pos;
	pos.QuadPart = npos; new_pos.QuadPart = 0;
	if (!SetFilePointerEx(fd, pos, &new_pos, FILE_BEGIN))
		return -1;
	return 0;
#else
	off_t new_pos = lseek(fd, npos, SEEK_SET);
	if (-1 == new_pos)
		return -1;
	return 0;
#endif
}

nd_int_t
nd_file_seekend(ND_FILE fd, nd_uint64_t *tell)
{
#ifdef __ND_WIN32__
	LARGE_INTEGER pos, new_pos;
	pos.QuadPart = 0; new_pos.QuadPart = 0;
	if (!SetFilePointerEx(fd, pos, &new_pos, FILE_END))
		return -1;
	if (tell) 
		*tell = new_pos.QuadPart;
	return 0;
#else
	off_t new_pos = lseek(fd, 0, SEEK_END);
	if (-1 == new_pos)
		return -1;
	if (tell)
		*tell = new_pos;
	return 0;
#endif
}

nd_int_t
nd_file_stat(ND_FILE fd, nd_file_stat_t *s)
{
#ifdef __ND_WIN32__
	LARGE_INTEGER size, tmp;
	FILETIME ct, at, mt;
	if (!GetFileSizeEx(fd, &size))
		return -1;
	s->file_size = size.QuadPart;

	if (!GetFileTime(fd, &ct, &at, &mt))
		return -1;

	tmp.LowPart = ct.dwLowDateTime; tmp.HighPart = ct.dwHighDateTime;
	s->file_ctime = tmp.QuadPart;

	tmp.LowPart = mt.dwLowDateTime; tmp.HighPart = mt.dwHighDateTime;
	s->file_mtime = tmp.QuadPart;
	return 0;
#else
	struct stat info;
	if (0 != fstat(fd, &info))
		return -1;

	s->file_size = info.st_size;
	s->file_ctime = info.st_ctime;
	s->file_mtime = info.st_mtime;
	return 0;
#endif
}

int 
ft_file_exists(const char* path)
{
#ifdef __ND_WIN32__
	DWORD r;
	wchar_t *wp = nd_str_utf8_to_wcs(path);
	if (!wp) return -1;
	r = GetFileAttributesW(wp);
	nd_free(wp);
	return (0xFFFFFFFF != r ? 0 : -1);
#else
	return (0 == access(path, F_OK) ? 0 : -1);
#endif
}

int
nd_file_delete(const char* fn)
{
#ifdef __ND_WIN32__
	wchar_t *wp = nd_str_utf8_to_wcs(fn);
	if (wp) {
		int r = DeleteFileW(wp);
		nd_free(wp);
		return r ? 0 : -1;
	}
	return -1;
#else
	if (0 == unlink(fn))
		return 0;
	else
		return -1;
#endif
}

int
nd_file_rename(const char* new_fn, const char* old_fn, int recover)
{
	if (0 == ft_file_exists(new_fn)) {
		if (recover == 0)
			return -1;
		else
			nd_file_delete(new_fn);
	}
#ifdef __ND_WIN32__
	{
		int r = -1;
		wchar_t *wnew = nd_str_utf8_to_wcs(new_fn);
		wchar_t *wold = nd_str_utf8_to_wcs(old_fn);
		if (wnew && wold) {
			r = _wrename(wold, wnew);
		}
		nd_free(wnew);
		nd_free(wold);
		return r;
	}
#else
	if (0 == rename(old_fn, new_fn))
		return 0;
	else
		return -1;
#endif
}

#ifdef __ND_WIN32__
int
__dir_exist(const char* path)
{
	int n;
	char *tmp;
	wchar_t *wtmp;
	WIN32_FIND_DATAW fd;
	HANDLE hFind = INVALID_HANDLE_VALUE;
	
	n = strlen(path);
	if (n < 1) {
		return -1;
	}

	tmp = nd_alloc(n + 2);
	strcpy(tmp, path);
	
	if (tmp[n - 1] == '\\' || tmp[n - 1] == '/') {
		tmp[n - 1] = 0;
	}

	wtmp = nd_str_utf8_to_wcs(tmp);
	if (wtmp)
		hFind = FindFirstFileW(wtmp, &fd);
	nd_free(tmp);
	nd_free(wtmp);

	if (hFind != INVALID_HANDLE_VALUE) {
		FindClose(hFind);
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			return 0;
		}
	}

	return -1;
}

nd_int_t
nd_dir_create(const char* path)
{
	if (0 == __dir_exist(path))
		return 0;
	else {
		char buf[1024];
		int i, len;

		len = strlen(path);
		if (len > sizeof(buf) - 2)
			return -1;

		strcpy(buf, path);
		if (buf[len - 1] != '\\' && buf[len - 1] != '/') {
			buf[len] = ND_PATH_SEPCH;
			len++;
		}

		for (i = 1; i < len; i++) {
			if (buf[i] == '/' || buf[i] == '\\') {
				wchar_t *ws;
				buf[i] = 0;
				ws = nd_str_utf8_to_wcs(buf);
				if (!ws)
					return -1;
				CreateDirectoryW(ws, NULL);
				nd_free(ws);
				buf[i] = ND_PATH_SEPCH;
			}
		}

		if (0 == __dir_exist(path))
			return 0;
	}

	return -1;
}
#else
int
nd_dir_create(const char* path)
{
	char buf[1024];
	int i, len;

	len = strlen(path);
	if (len > sizeof(buf) - 2)
		return -1;

	strcpy(buf, path);
	if (buf[len - 1] != '\\' && buf[len - 1] != '/') {
		buf[len - 1] = ND_PATH_SEPCH;
		len++;
	}

	for (i = 1; i < len; i++) {
		if (buf[i] == '/' || buf[i] == '\\') {
			buf[i] = 0;
			if (0 != access(buf, 0)) {
				if (mkdir(buf, 0755) == -1) {
					return   -1;
				}
			}
			buf[i] = ND_PATH_SEPCH;
		}
	}

	return   0;
}
#endif

