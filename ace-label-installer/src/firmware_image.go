package main

import (
	"compress/flate"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"time"
)

const firmwareZIP = "37fec0a391d0e072ce91dace806c50209117906dc009bf5b3ea8ef6a2ae10fb5"
const firmwareBIN = "97b0d405347b5dac6e8df4af58a2293c875fce0a20d94a533b582b386b3cc3e0"
const firmwareSize int64 = 268389986
const firmwareZIPSize int64 = 244458260

// The sole approved ZIP contains a raw DEFLATE stream for firmware.bin.
// The SHA-256 check below authenticates the complete ZIP and these bounds.
const firmwareZIPMemberOffset int64 = 70
const firmwareZIPCompressedSize int64 = 244457849
const firmwarePublisher = "https://postapocalyptic-diy.com/mult1ace-multi-ace-pro-software-for-snapmaker-u1/"

type checkedImage struct {
	*os.File
	dir string
}

func (f *checkedImage) discard() {
	f.Close()
	os.Remove(filepath.Join(f.dir, "firmware.bin"))
	os.Remove(f.dir)
}
func prepareImage(path string) (*checkedImage, error) {
	src, err := os.Open(path)
	if err != nil {
		return nil, err
	}
	defer src.Close()
	st, err := src.Stat()
	if err != nil {
		return nil, err
	}
	if !st.Mode().IsRegular() {
		return nil, errors.New("Select a regular firmware ZIP or BIN file.")
	}
	var r io.Reader = src
	if st.Size() == firmwareZIPSize {
		h := sha256.New()
		if _, err = io.Copy(h, io.LimitReader(src, firmwareZIPSize+1)); err != nil {
			return nil, err
		}
		if hex.EncodeToString(h.Sum(nil)) != firmwareZIP {
			return nil, errors.New("This ZIP does not match the publisher’s 2.01 bundle.")
		}
		section := io.NewSectionReader(src, firmwareZIPMemberOffset, firmwareZIPCompressedSize)
		inner := flate.NewReader(section)
		defer inner.Close()
		r = inner
	} else if st.Size() != firmwareSize {
		return nil, errors.New("Select the PAXX 2.2.0 1721d0f + MultiACE 2.01 ZIP or firmware.bin.")
	}
	dir, err := os.MkdirTemp("", "snorca-image-")
	if err != nil {
		return nil, err
	}
	f, err := os.OpenFile(filepath.Join(dir, "firmware.bin"), os.O_CREATE|os.O_EXCL|os.O_RDWR, 0600)
	if err != nil {
		os.Remove(dir)
		return nil, err
	}
	result := &checkedImage{f, dir}
	hash := sha256.New()
	n, err := io.Copy(io.MultiWriter(f, hash), io.LimitReader(r, firmwareSize+1))
	if err != nil || n != firmwareSize || hex.EncodeToString(hash.Sum(nil)) != firmwareBIN {
		result.discard()
		return nil, errors.New("Firmware verification failed. Select the matching 2.01 bundle.")
	}
	if _, err = f.Seek(0, io.SeekStart); err != nil {
		result.discard()
		return nil, err
	}
	return result, nil
}

// The publisher may replace the file behind this URL. The caller still checks both
// the downloaded ZIP and extracted image against the release pins before use.
const firmwareDownloadURL = "https://postapocalyptic-diy.com/download/2803/"

func downloadFirmwareImage() (*checkedImage, error) {
	c := &http.Client{Timeout: 6 * time.Minute, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}
	res, err := c.Get(firmwareDownloadURL)
	if err != nil {
		return nil, fmt.Errorf("Could not download firmware: %w", err)
	}
	defer res.Body.Close()
	if res.StatusCode != http.StatusOK || (res.ContentLength >= 0 && res.ContentLength != firmwareZIPSize) {
		return nil, fmt.Errorf("The publisher did not return the pinned firmware archive (HTTP %d). Choose a verified local copy.", res.StatusCode)
	}
	f, err := os.CreateTemp("", "snorca-publisher-*.zip")
	if err != nil {
		return nil, err
	}
	defer os.Remove(f.Name())
	n, err := io.Copy(f, io.LimitReader(res.Body, firmwareZIPSize+1))
	cerr := f.Close()
	if err != nil {
		return nil, err
	}
	if cerr != nil {
		return nil, cerr
	}
	if n != firmwareZIPSize {
		return nil, errors.New("Incomplete firmware download.")
	}
	return prepareImage(f.Name())
}
