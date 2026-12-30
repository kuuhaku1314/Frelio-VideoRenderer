/*
*      Copyright (C) 2010-2017 Hendrik Leppkes
*      http://www.1f0.de
*
*  This program is free software; you can redistribute it and/or modify
*  it under the terms of the GNU General Public License as published by
*  the Free Software Foundation; either version 2 of the License, or
*  (at your option) any later version.
*
*  This program is distributed in the hope that it will be useful,
*  but WITHOUT ANY WARRANTY; without even the implied warranty of
*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*  GNU General Public License for more details.
*
*  You should have received a copy of the GNU General Public License along
*  with this program; if not, write to the Free Software Foundation, Inc.,
*  51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/

#include "stdafx.h"
#include "MediaSampleSideData.h"

CMediaSampleSideData::CMediaSampleSideData(LPCTSTR pName, CBaseAllocator *pAllocator, HRESULT *phr, LPBYTE pBuffer, LONG length)
  : CMediaSample(pName, pAllocator, phr, pBuffer, length)
{
}

CMediaSampleSideData::~CMediaSampleSideData()
{
  ReleaseSideData();
}

STDMETHODIMP CMediaSampleSideData::QueryInterface(REFIID riid, __deref_out void **ppv)
{
  CheckPointer(ppv, E_POINTER);
  ValidateReadWritePtr(ppv, sizeof(PVOID));

  if (riid == __uuidof(frelio::IPulse))
    return GetInterface(static_cast<frelio::IPulse*>(this), ppv);
  if (riid == __uuidof(frelio::ISample))
    return GetInterface(static_cast<frelio::ISample*>(this), ppv);
  if (riid == __uuidof(IMediaSideData)) {
    return GetInterface((IMediaSideData*) this, ppv);
  }
  else {
    return __super::QueryInterface(riid, ppv);
  }
}

STDMETHODIMP_(ULONG) CMediaSampleSideData::Release()
{
  /* Decrement our own private reference count */
  LONG lRef;
  if (m_cRef == 1) {
    lRef = 0;
    m_cRef = 0;
  }
  else {
    lRef = InterlockedDecrement(&m_cRef);
  }
  ASSERT(lRef >= 0);

  /* Did we release our final reference count */
  if (lRef == 0) {
    /* Free all resources */
    if (m_dwFlags & Sample_TypeChanged) {
      SetMediaType(NULL);
    }
    ASSERT(m_pMediaType == NULL);
    m_dwFlags = 0;
    m_dwTypeSpecificFlags = 0;
    m_dwStreamId = AM_STREAM_MEDIA;

    m_hostReady = false;
    m_pulse = nullptr;
    m_timing = nullptr;
    m_ticket = 0;
    m_frame.Release();
    ReleaseSideData();

    /* This may cause us to be deleted */
    // Our refcount is reliably 0 thus no-one will mess with us
    m_pAllocator->ReleaseBuffer(this);
  }
  return (ULONG)lRef;
}

void CMediaSampleSideData::ReleaseSideData()
{
  CAutoLock Lock(&m_csSideData);

  for (auto& [guid, sd] : m_SideData) {
    _aligned_free(sd.pData);
  }

  m_SideData.clear();
}

// IMediaSideData
STDMETHODIMP CMediaSampleSideData::SetSideData(GUID guidType, const BYTE *pData, size_t size)
{
  if (!pData || !size)
    return E_POINTER;

  CAutoLock Lock(&m_csSideData);

  auto it = m_SideData.find(guidType);
  if (it != m_SideData.end())
  {
    SideDataEntry *sd = &(it->second);
    BYTE *newData = (BYTE *)_aligned_realloc(sd->pData, size, 16);
    if (newData) {
      sd->size = size;
      sd->pData = newData;
      memcpy(newData, pData, size);
    }
    else
    {
      return E_OUTOFMEMORY;
    }
  }
  else
  {
    SideDataEntry sd;
    sd.pData = (BYTE *)_aligned_malloc(size, 16);
    if (sd.pData) {
      sd.size = size;
      memcpy(sd.pData, pData, size);
    }
    else
    {
      return E_OUTOFMEMORY;
    }

    m_SideData[guidType] = sd;
  }

  return S_OK;
}

STDMETHODIMP CMediaSampleSideData::GetSideData(GUID guidType, const BYTE **pData, size_t *pSize)
{
  if (!pData || !pSize)
    return E_POINTER;

  CAutoLock Lock(&m_csSideData);

  auto it = m_SideData.find(guidType);
  if (it != m_SideData.end())
  {
    *pData = it->second.pData;
    *pSize = it->second.size;

    return S_OK;
  }

  return E_FAIL;
}

STDMETHODIMP CMediaSampleSideData::Attach(HMODULE bridge, INT64 ticket, int w, int h, int bits, int pitch)
{
  if (!bridge || m_frame || h <= 0 || w <= 0 || pitch <= 0 ||
      INT64(pitch) * (INT64(h) + h / 2) > m_cbBuffer) return E_INVALIDARG;
  auto *frame = new(std::nothrow) frelio::Lease(bridge, ticket, w, h, bits, pitch);
  if (!frame) return E_OUTOFMEMORY;
  if (!frame->valid()) {
    frame->Release();
    return E_FAIL;
  }
  m_frame.Attach(frame);
  // The lease pins this exact module until the sample releases the callback.
  // Resolve the optional export on delivery, never in the Present path.
  // Only a matching bridge can opt in to the per-sample timing protocol.
  if (frelio::pulseEnabled()) {
    m_timing = reinterpret_cast<frelio::TimingFn>(GetProcAddress(bridge, "FrelioGpuTiming"));
  }
  m_pulse = reinterpret_cast<frelio::PulseFn>(GetProcAddress(bridge, "FrelioGpuPulse"));
  m_ticket = ticket;
  return S_OK;
}

STDMETHODIMP CMediaSampleSideData::Frame(frelio::IFrame **out)
{
  if (!out) return E_POINTER;
  *out = nullptr;
  return m_frame ? m_frame.CopyTo(out) : S_FALSE;
}

STDMETHODIMP CMediaSampleSideData::GetPointer(BYTE **ptr)
{
  if (!ptr) return E_POINTER;
  *ptr = nullptr;
  CAutoLock lock(&m_csSideData);
  if (m_frame && !m_hostReady) {
    if (m_frame->Read(m_pBuffer, m_cbBuffer) != S_OK) return E_FAIL;
    m_hostReady = true;
  }
  return CMediaSample::GetPointer(ptr);
}

STDMETHODIMP CMediaSampleSideData::GetProperties(DWORD size, BYTE *props)
{
  CAutoLock lock(&m_csSideData);
  const auto hr = CMediaSample::GetProperties(size, props);
  // Only the directly connected renderer can receive this sample. DirectShow
  // asks for the flags during PrepareReceive, long before it needs pixels.
  if (SUCCEEDED(hr) && m_frame && !m_hostReady && size > offsetof(AM_SAMPLE2_PROPERTIES, pbBuffer)) {
    const size_t pos = offsetof(AM_SAMPLE2_PROPERTIES, pbBuffer);
    memset(props + pos, 0, std::min<size_t>(size - pos, sizeof(BYTE*)));
  }
  return hr;
}
