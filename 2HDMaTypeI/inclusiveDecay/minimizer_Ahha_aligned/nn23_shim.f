c     Minimal interface to MadGraph's NNPDFDriver.f (nn23lo1 grid), callable from C++.
c     The grid file is taken from the environment variable NN23GRID.
      subroutine OpenData(fname)
      implicit none
      character*(*) fname
      integer IU
      common/IU/IU
      IU = 44
      open(IU, file=fname, status='old')
      end

      subroutine nnsetup()
      implicit none
      character*1024 path
      call getenv('NN23GRID', path)
      call NNPDFDriver(trim(path))
      call NNinitPDF(0)
      end

      subroutine nngluon(x, q, xg)
      implicit none
      double precision x, q, xg, xpdf(-6:7)
      call NNevolvePDF(x, q, xpdf)
      xg = xpdf(0)
      end
