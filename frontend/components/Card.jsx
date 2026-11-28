import React from 'react';
import './styles/card.css';

const Card = ({ params }) => {
  return (
    <article className="animeCard">
      <div className="imageWrapper">
        <img src={params.imageUri} alt={params.name} referrerPolicy="no-referrer" />
      </div>
      <div className="cardTitle" title={params.name}>
        {params.name}
      </div>
    </article>
  );
};

export default Card;
