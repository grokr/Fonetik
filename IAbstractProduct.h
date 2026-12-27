/*! \class IAbstractProduct
 *  \brief Root of every product the Application (abstract factory) builds:
 *         spellers, speller implementations, comparison functions and containers.
 *  Reconstructed in the 2026 port (the original header was not in the repository).
 */
#ifndef __IABSTRACTPRODUCT_H__
#define __IABSTRACTPRODUCT_H__

#include "Constants.h"

namespace SpellChecker
{
	class TYPODLL_API IAbstractProduct
	{
	public:
		virtual ~IAbstractProduct(){}
		// tuned (live settings): re-read this product's settings from the Application's in-memory
		// ini data. Called by Application::applySettings; products with no settings keep the no-op.
		virtual void reloadParameters(){}
	protected:
		IAbstractProduct(){}
	};
};

#endif //__IABSTRACTPRODUCT_H__
